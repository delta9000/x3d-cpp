// external_geom_seam_test.cpp — proves the externalGeometryResolver seam
// end-to-end without any ext module. An unexpanded InlineGeometry (recognized==false)
// triggers the resolver; a non-empty PackedMesh causes emitPacked(); the
// RenderItem's geometry_ext.kind == Packed.
#include "GeoFrame.hpp"
#include "SceneExtractor.hpp"
#include "MeshBuilder.hpp"
#include "x3d/nodes/X3DNode.hpp"
#include "PackedMesh.hpp"
#include "RenderItemRefs.hpp"
#include "RuntimeSession.hpp"
#include "X3DDocument.hpp"
#include "X3DParse.hpp"
#include "X3DExecutionContext.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include "X3DScene.hpp"

#include <any>
#include "doctest/doctest.h"
#include "scene_test_helpers.hpp"
#include <cstdint>
#include <cstring>
#include <memory>
#include <map>
#include <string>
#include <utility>
#include <vector>

using namespace x3d::core;
using namespace x3d::nodes;
using namespace x3d::runtime;
using namespace x3d::runtime::extract;
using x3d::test::setF;
using x3d::test::addChild;

// Build one non-indexed triangle with Float positions.
static PackedMesh makeTrianglePacked() {
  PackedMesh m;
  std::vector<uint8_t> pos(3 * 3 * sizeof(float), 0);
  float verts[9] = {0,0,0, 1,0,0, 0,1,0};
  std::memcpy(pos.data(), verts, pos.size());
  VertexBufferView pv;
  pv.component_type = ComponentType::Float;
  pv.components_per_vertex = 3;
  pv.vertex_count = 3;
  m.set_attrib(VertexAttrib::Position, pv, std::move(pos));
  m.vertex_count = 3;
  m.index_count = 0; // non-indexed is fine
  return m;
}

TEST_CASE("external geom seam: an unrecognized InlineGeometry triggers the resolver") {
  bool rec = true;
  auto geom = createX3DNode("InlineGeometry");
  auto mesh = buildLocalMesh(geom.get(), geo::builtinProjection(), MeshBuildOptions{}, &rec);
  CHECK((!rec && mesh.indices.empty())); // still unrecognized
}

TEST_CASE("external geom seam: without a resolver an unsupported geometry is skipped") {
  auto root = createX3DNode("Group");
  auto geom = createX3DNode("InlineGeometry");
  auto shape = createX3DNode("Shape");
  setF(shape, "geometry", std::any(std::shared_ptr<X3DNode>(geom)));
  addChild(root, shape);

  Scene scene;
  scene.addRootNode(root);
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  extract::SceneExtractor ex(ctx, scene);
  auto snap = ex.fullSnapshot();
  CHECK((snap.added.empty())); // no resolver → still skipped
}

TEST_CASE("external geom seam: a resolved PackedMesh is emitted as a packed item") {
  auto root = createX3DNode("Group");
  auto geom = createX3DNode("InlineGeometry");
  auto shape = createX3DNode("Shape");
  setF(shape, "geometry", std::any(std::shared_ptr<X3DNode>(geom)));
  addChild(root, shape);

  Scene scene;
  scene.addRootNode(root);
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);

  MeshBuildOptions opts;
  opts.externalGeometryResolver = [](const ExternalGeometryRequest &) -> PackedMesh {
    return makeTrianglePacked();
  };

  extract::SceneExtractor ex(ctx, scene, opts);
  auto snap = ex.fullSnapshot();
  REQUIRE(snap.added.size() == 1);
  const RenderItem &item = ex.item(snap.added.front());
  REQUIRE(item.geometry_ext.is_packed());
  CHECK(item.geometry_ext.packed->vertex_count == 3);
  REQUIRE(item.mesh == emptyMeshRef());
  CHECK(item.mesh->positions.empty());
  // Packed items count toward the scene bounds (read from the slab here).
  const Aabb bounds = ex.sceneWorldBounds();
  REQUIRE_FALSE(bounds.empty);
  CHECK(bounds.min.x == 0.0f);
  CHECK(bounds.max.x == 1.0f);
  CHECK(bounds.max.y == 1.0f);
}

TEST_CASE("external geom seam: USE placements share one packed payload") {
  auto root = createX3DNode("Group");
  auto geom = createX3DNode("InlineGeometry");
  auto shape = createX3DNode("Shape");
  setF(shape, "geometry", std::any(std::shared_ptr<X3DNode>(geom)));
  auto moved = createX3DNode("Transform");
  setF(moved, "translation", std::any(SFVec3f{5, 0, 0}));
  addChild(moved, shape);
  addChild(root, shape);
  addChild(root, moved);

  Scene scene;
  scene.addRootNode(root);
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  MeshBuildOptions opts;
  int resolves = 0;
  opts.externalGeometryResolver = [&](const ExternalGeometryRequest &) -> PackedMesh {
    ++resolves;
    return makeTrianglePacked();
  };
  extract::SceneExtractor ex(ctx, scene, opts);
  auto snap = ex.fullSnapshot();
  REQUIRE(snap.added.size() == 2);
  const RenderItem &a = ex.item(snap.added[0]);
  const RenderItem &b = ex.item(snap.added[1]);
  REQUIRE((a.geometry_ext.is_packed() && b.geometry_ext.is_packed()));
  CHECK(resolves == 1);
  CHECK(a.geometry_ext.packed == b.geometry_ext.packed); // one allocation
  // Bounds cover both placements, each with its own transform.
  CHECK(ex.sceneWorldBounds().max.x == 6.0f);
}

namespace {
// A host's own geometry node, which only the resolver can read. An edit that
// brings an InlineGeometry is never followed in place.
class HostGeometry : public X3DNode {
public:
  std::string nodeTypeName() const override { return "HostGeometry"; }
  std::string defaultContainerField() const override { return "geometry"; }
  const FieldTable &fields() const override {
    static const FieldTable none;
    return none;
  }
  void accept(NodeVisitor &) const override {}
};
} // namespace

TEST_CASE("external geom seam: geometry that arrives with an edit is asked for once a tick") {
  int asked = 0;
  SessionOptions options;
  options.meshOptions.externalGeometryResolver = [&](const ExternalGeometryRequest &) {
    return ++asked < 3 ? ExternalGeometryResult::pending() : ExternalGeometryResult(makeTrianglePacked());
  };
  X3DDocument doc;
  const auto group = createX3DNode("Group");
  doc.scene.addRootNode(group);
  auto session = RuntimeSession::create(std::move(doc), std::move(options));
  session->fullSnapshot();
  const auto geom = std::make_shared<HostGeometry>();
  const auto shape = createX3DNode("Shape");
  setF(shape, "geometry", SFNode(geom));
  session->insertNode(group.get(), "children", 0, shape);
  for (int tick = 1; tick <= 3; ++tick) {
    session->tick(tick);
    const auto delta = session->delta();
    CHECK(asked == tick);
    CHECK_FALSE(delta.replacement);
    CHECK(delta.added.size() == (tick == 3 ? 1u : 0u));
  }
}

TEST_CASE("external geom seam: session passes provenance on walk and pending retry") {
  const auto geom = createX3DNode("InlineGeometry");
  auto shape = createX3DNode("Shape");
  setF(shape, "geometry", geom);
  X3DDocument doc;
  doc.scene.addRootNode(shape);

  std::string expectedBase = "/fallback";
  SUBCASE("geometry source document") {
    expectedBase = "/scenes/child";
    doc.scene.nodeBaseUrls[geom] = expectedBase;
  }
  SUBCASE("session fallback for a node without provenance") {}

  constexpr auto kind = AssetKind::ExternalGeometry;
  const MFString urls{"missing.bin", "", "mesh.bin", "unused.bin"};
  std::vector<std::string> attemptedUrls;
  bool ready = false;
  SessionOptions options;
  options.standardRuntime = false;
  options.baseUrl = "/fallback";
  options.assetResolver = [](const std::string &, AssetKind) {
    FAIL("the contextual asset resolver takes precedence");
    return AssetResult::makeFailed();
  };
  options.assetResolverWithBase = [&](const std::string &url, AssetKind assetKind,
                                      const std::string &base) {
    CHECK(assetKind == kind);
    CHECK(base == expectedBase);
    attemptedUrls.push_back(url);
    if (url != "mesh.bin") return AssetResult::makeFailed();
    return ready ? AssetResult::makeReady({1}) : AssetResult::makePending();
  };
  options.meshOptions.externalGeometryResolver =
      [&](const ExternalGeometryRequest &request) {
    CHECK(request.node == geom.get());
    CHECK(request.baseUrl == expectedBase);
    REQUIRE(request.resourceResolver);
    std::size_t chosen = 0;
    ResourceRequest resource;
    resource.baseUrl = request.baseUrl;
    resource.kind = kind;
    resource.source = request.node;
    resource.field = "url";
    const auto asset = resolveCandidates(request.resourceResolver, urls, resource, &chosen);
    CHECK(chosen == 2);
    REQUIRE((asset.ready() || asset.pending()));
    return asset.ready() ? ExternalGeometryResult(makeTrianglePacked())
                         : ExternalGeometryResult::pending();
  };
  auto session = RuntimeSession::create(std::move(doc), std::move(options));
  CHECK(session->fullSnapshot().added.empty());
  CHECK(attemptedUrls == MFString{"missing.bin", "mesh.bin"});
  ready = true;
  session->tick(1);
  const auto delta = session->delta();
  REQUIRE(delta.added.size() == 1);
  CHECK(session->extractor().item(delta.added.front()).geometry_ext.is_packed());
  CHECK(attemptedUrls == MFString{"missing.bin", "mesh.bin", "missing.bin", "mesh.bin"});
  CHECK(session->extractor().geometryDiagnostics().empty());
}

TEST_CASE("external geom seam: the request carries the session's selected asset resolver") {
  const auto geom = createX3DNode("InlineGeometry");
  auto shape = createX3DNode("Shape");
  setF(shape, "geometry", geom);
  X3DDocument doc;
  doc.scene.addRootNode(shape);
  doc.scene.nodeBaseUrls[geom] = "/source";

  int assetCalls = 0;
  SessionOptions options;
  options.standardRuntime = false;
  options.assetResolver = [&](const std::string &url, AssetKind kind) {
    ++assetCalls;
    CHECK(url == "mesh.bin");
    CHECK(kind == AssetKind::ExternalGeometry);
    return AssetResult::makeReady({1});
  };
  SUBCASE("URL-only asset resolver") {
    options.meshOptions.externalGeometryResolver =
        [&](const ExternalGeometryRequest &request) {
      CHECK(request.node == geom.get());
      CHECK(request.baseUrl == "/source");
      REQUIRE(request.resourceResolver);
      const auto asset = resolveCandidates(request.resourceResolver, {"mesh.bin"},
          {"", request.baseUrl, AssetKind::ExternalGeometry, request.node, "url"});
      REQUIRE(asset.ready());
      return makeTrianglePacked();
    };
  }
  SUBCASE("contextual asset resolver") {
    options.assetResolverWithBase = [&](const std::string &url, AssetKind kind,
                                        const std::string &base) {
      ++assetCalls;
      CHECK(url == "mesh.bin");
      CHECK(kind == AssetKind::ExternalGeometry);
      CHECK(base == "/source");
      return AssetResult::makeReady({2});
    };
    options.meshOptions.externalGeometryResolver = [&](const ExternalGeometryRequest &request) {
      CHECK(request.node == geom.get());
      REQUIRE(request.resourceResolver);
      const auto asset = resolveCandidates(request.resourceResolver, {"mesh.bin"},
          {"", request.baseUrl, AssetKind::ExternalGeometry, request.node, "url"});
      REQUIRE(asset.ready());
      CHECK(asset.bytes == std::vector<std::uint8_t>{2});
      return makeTrianglePacked();
    };
  }
  auto session = RuntimeSession::create(std::move(doc), std::move(options));
  CHECK(session->fullSnapshot().added.size() == 1);
  CHECK(assetCalls == 1);
}

TEST_CASE("external geom seam: an answer that arrives during a delta places every waiting USE") {
  const auto geom = createX3DNode("InlineGeometry");
  auto waiting = createX3DNode("Shape"), hidden = createX3DNode("Shape"), choice = createX3DNode("Switch");
  setF(waiting, "geometry", geom);
  setF(hidden, "geometry", geom);
  addChild(choice, hidden);
  X3DDocument doc;
  doc.scene.addRootNode(waiting);
  doc.scene.addRootNode(choice);
  int pendingAnswers = 1000;
  SessionOptions options;
  options.meshOptions.externalGeometryResolver = [&](const ExternalGeometryRequest &) {
    return pendingAnswers-- > 0 ? ExternalGeometryResult::pending() : ExternalGeometryResult(makeTrianglePacked());
  };
  auto session = RuntimeSession::create(std::move(doc), std::move(options));
  session->tick(1);
  CHECK(session->delta().added.empty());
  // The waiting Shape is asked for first, then the one the Switch brings in.
  pendingAnswers = 1;
  session->context().postEvent(choice.get(), "whichChoice", SFInt32{0});
  session->tick(2);
  const auto placed = session->delta();
  REQUIRE(placed.added.size() == 2);
  const auto &ex = session->extractor();
  CHECK(ex.item(placed.added[0]).geometry == ex.item(placed.added[1]).geometry);
  session->tick(3);
  const auto idle = session->delta();
  CHECK(idle.added.empty());
  CHECK(idle.updatedGeometry.empty());
}

TEST_CASE("external geom seam: an empty PackedMesh is pending and not emitted") {
  auto root = createX3DNode("Group");
  auto geom = createX3DNode("InlineGeometry");
  auto shape = createX3DNode("Shape");
  setF(shape, "geometry", std::any(std::shared_ptr<X3DNode>(geom)));
  addChild(root, shape);

  Scene scene;
  scene.addRootNode(root);
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);

  MeshBuildOptions opts;
  opts.externalGeometryResolver = [](const ExternalGeometryRequest &) -> PackedMesh {
    return PackedMesh{}; // empty = Pending
  };

  extract::SceneExtractor ex(ctx, scene, opts);
  auto snap = ex.fullSnapshot();
  CHECK((snap.added.empty())); // empty PackedMesh → Pending → not emitted
}

TEST_CASE("delta oracle: packed geometry field edits refresh payload and membership") {
  auto geom = createX3DNode("InlineGeometry"), shape = createX3DNode("Shape");
  setF(geom, "url", MFString{"1"}); setF(shape, "geometry", geom);
  Scene scene; scene.rootNodes = {shape};
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  bool pending = false;
  SUBCASE("ready baseline") {}
  SUBCASE("pending baseline") { pending = true; }
  int calls = 0;
  MeshBuildOptions options;
  options.externalGeometryResolver = [&](const ExternalGeometryRequest &request) {
    const X3DNode *n = request.node;
    ++calls;
    if (pending) return PackedMesh{};
    auto mesh = makeTrianglePacked();
    float x = std::stof(geombounds::getField<MFString>(*n, "url", {"0"}).front());
    std::memcpy(mesh.attribute_data[0].data(), &x, sizeof x);
    return mesh;
  };
  SceneExtractor ex(ctx, scene, options);
  auto initial = ex.fullSnapshot();
  CHECK(initial.added.size() == (pending ? 0 : 1));
  std::map<RenderItemId, RenderItem> mirror;
  for (auto id : initial.added) mirror[id] = ex.item(id);
  for (int edit : {2, 3, 4}) {
    pending = edit == 3;
    ctx.postEvent(geom.get(), "url", MFString{std::to_string(edit)}); ctx.tick(1);
    const int before = calls;
    auto d = ex.delta();
    CHECK(calls == before + 1);
    for (auto id : d.removed) mirror.erase(id);
    for (const auto *ids : {&d.added, &d.updatedGeometry})
      for (auto id : *ids) mirror[id] = ex.item(id);
    SceneExtractor oracle(ctx, scene, options);
    auto full = oracle.fullSnapshot();
    REQUIRE(mirror.size() == full.added.size());
    if (!pending) {
      REQUIRE(mirror.size() == 1);
      CHECK(mirror.begin()->second.geometry_ext.packed->attribute_data ==
            oracle.item(full.added[0]).geometry_ext.packed->attribute_data);
    }
  }
}

TEST_CASE("delta oracle: pending packed completion retries without a field edit") {
  auto shape = createX3DNode("Shape");
  setF(shape, "geometry", createX3DNode("InlineGeometry"));
  Scene scene; scene.rootNodes = {shape};
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  bool ready = false;
  int calls = 0;
  MeshBuildOptions options;
  options.externalGeometryResolver = [&](const ExternalGeometryRequest &) {
    ++calls;
    return ready ? makeTrianglePacked() : PackedMesh{};
  };
  SceneExtractor ex(ctx, scene, options);
  CHECK(ex.fullSnapshot().added.empty());
  ready = true; ctx.tick(1);
  auto d = ex.delta();
  REQUIRE(d.added.size() == 1);
  const auto payload = ex.item(d.added[0]).geometry_ext.packed->attribute_data;
  CHECK(calls == 2);
  ctx.tick(2);
  CHECK(ex.delta().updatedGeometry.empty());
  CHECK(calls == 2);
  SceneExtractor oracle(ctx, scene, options);
  auto full = oracle.fullSnapshot();
  REQUIRE(full.added.size() == 1);
  CHECK(payload == oracle.item(full.added[0]).geometry_ext.packed->attribute_data);
}

TEST_CASE("external geom seam: Unsupported and Failed are counted and not retried") {
  using Status = ExternalGeometryResult::Status;
  using Reason = ResourceDiagnostic::Reason;
  for (Status answer : {Status::Unsupported, Status::Failed}) {
    CAPTURE(int(answer));
    auto geom = createX3DNode("InlineGeometry"), shape = createX3DNode("Shape");
    geom->setDEF("Refused");
    setF(geom, "url", MFString{"1"}); setF(shape, "geometry", geom);
    Scene scene; scene.rootNodes = {shape};
    scene.nodeBaseUrls[geom] = "/scene/source";
    X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
    int calls = 0;
    bool pending = false;
    bool ready = false;
    const Reason reason = answer == Status::Unsupported ? Reason::Unsupported : Reason::Unresolved;
    MeshBuildOptions options;
    options.externalGeometryResolver = [&](const ExternalGeometryRequest &) {
      ++calls;
      if (ready) return ExternalGeometryResult(makeTrianglePacked());
      if (pending) return ExternalGeometryResult::pending();
      ResourceDiagnostic diagnostic;
      diagnostic.reason = reason;
      diagnostic.field = "coordUrl";
      diagnostic.url = std::to_string(calls) + ".bin";
      return answer == Status::Unsupported ? ExternalGeometryResult::unsupported(diagnostic)
                                           : ExternalGeometryResult::failed(diagnostic);
    };
    SceneExtractor ex(ctx, scene, options);
    CHECK(ex.fullSnapshot().added.empty());
    CHECK(calls == 1);
    const auto &counted = answer == Status::Unsupported ? ex.skippedGeometryCounts()
                                                        : ex.failedGeometryCounts();
    const auto &other = answer == Status::Unsupported ? ex.failedGeometryCounts()
                                                      : ex.skippedGeometryCounts();
    CHECK(counted.at("InlineGeometry") == 1);
    CHECK(other.empty());
    const auto &diagnostics = ex.geometryDiagnostics();
    REQUIRE(diagnostics.size() == 1);
    const auto &diagnostic = diagnostics.at(geom.get());
    CHECK(diagnostic.reason == reason);
    CHECK(diagnostic.nodeType == "InlineGeometry");
    CHECK(diagnostic.nodeDEF == "Refused");
    CHECK(diagnostic.field == "coordUrl");
    CHECK(diagnostic.url == "1.bin");
    CHECK(diagnostic.sourceUrl == "/scene/source");

    // No retry without an edit, unlike Pending.
    ctx.tick(1);
    CHECK(ex.delta().added.empty());
    CHECK(calls == 1);

    // A field edit asks again; a second refusal is counted as well.
    ctx.postEvent(geom.get(), "url", MFString{"3"}); ctx.tick(2);
    CHECK(ex.delta().added.empty());
    CHECK(calls == 2);
    CHECK(counted.at("InlineGeometry") == 2);
    CHECK(other.empty());
    REQUIRE(diagnostics.size() == 1);
    CHECK(diagnostics.at(geom.get()).url == "2.bin");

    // A new Pending answer clears the refusal and schedules another attempt.
    pending = true;
    ctx.postEvent(geom.get(), "url", MFString{"2"}); ctx.tick(3);
    CHECK(ex.delta().added.empty());
    CHECK(calls == 3);
    CHECK(counted.at("InlineGeometry") == 2);
    CHECK(diagnostics.empty());

    // The retry needs no field edit now.
    ready = true;
    ctx.tick(4);
    auto d = ex.delta();
    CHECK(calls == 4);
    REQUIRE(d.added.size() == 1);
    CHECK(ex.item(d.added[0]).geometry_ext.is_packed());
    CHECK(diagnostics.empty());

    // A full walk recounts.
    ex.fullSnapshot();
    CHECK(ex.skippedGeometryCounts().empty());
    CHECK(ex.failedGeometryCounts().empty());
  }
}

TEST_CASE("external geom seam: shared refusing geometry counts each placement once") {
  const auto geom = createX3DNode("InlineGeometry");
  const auto first = createX3DNode("Shape");
  const auto second = createX3DNode("Shape");
  setF(first, "geometry", geom);
  setF(second, "geometry", geom);
  Scene scene;
  scene.rootNodes = {first, second};
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  MeshBuildOptions options;
  int attempts = 0;
  options.externalGeometryResolver = [&](const ExternalGeometryRequest &) {
    ++attempts;
    return ExternalGeometryResult::unsupported();
  };
  SceneExtractor ex(ctx, scene, options);
  CHECK(ex.fullSnapshot().added.empty());
  CHECK(attempts == 1);
  CHECK(ex.skippedGeometryCounts().at("InlineGeometry") == 2);
  CHECK(ex.failedGeometryCounts().empty());
  REQUIRE(ex.geometryDiagnostics().size() == 1);
  CHECK(ex.geometryDiagnostics().at(geom.get()).reason == ResourceDiagnostic::Reason::Unsupported);
}

TEST_CASE("external geom seam: a malformed Ready mesh is rejected on walk and refresh") {
  const auto geom = createX3DNode("InlineGeometry");
  const auto shape = createX3DNode("Shape");
  geom->setDEF("Mesh");
  setF(geom, "url", MFString{"1"});
  setF(shape, "geometry", geom);
  Scene scene;
  scene.rootNodes = {shape};
  scene.nodeBaseUrls[geom] = "/scene/source";
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);

  bool malformed = false;
  SUBCASE("invalid on the full walk") { malformed = true; }
  SUBCASE("invalid on a field edit") {}
  const bool initiallyMalformed = malformed;
  MeshBuildOptions options;
  options.externalGeometryResolver = [&](const ExternalGeometryRequest &) {
    auto mesh = makeTrianglePacked();
    if (malformed) mesh.attribute_data.front().pop_back();
    return mesh;
  };
  SceneExtractor ex(ctx, scene, options);
  const auto snapshot = ex.fullSnapshot();
  REQUIRE(snapshot.added.size() == (initiallyMalformed ? 0 : 1));
  if (!initiallyMalformed) {
    malformed = true;
    ctx.postEvent(geom.get(), "url", MFString{"2"});
    ctx.tick(1);
    const auto delta = ex.delta();
    CHECK(delta.removed == snapshot.added);
    CHECK(delta.added.empty());
    CHECK(delta.updatedGeometry.empty());
  }
  CHECK(ex.skippedGeometryCounts().empty());
  CHECK(ex.failedGeometryCounts().at("InlineGeometry") == 1);
  REQUIRE(ex.geometryDiagnostics().size() == 1);
  const auto &diagnostic = ex.geometryDiagnostics().at(geom.get());
  CHECK(diagnostic.reason == ResourceDiagnostic::Reason::Malformed);
  CHECK(diagnostic.nodeType == "InlineGeometry");
  CHECK(diagnostic.nodeDEF == "Mesh");
  CHECK(diagnostic.sourceUrl == "/scene/source");

  malformed = false;
  ctx.postEvent(geom.get(), "url", MFString{"3"});
  ctx.tick(2);
  const auto recovered = ex.delta();
  REQUIRE(recovered.added.size() == 1);
  CHECK(ex.geometryDiagnostics().empty());
}

TEST_CASE("external geom seam: a PackedMesh-returning resolver keeps its meaning") {
  CHECK(ExternalGeometryResult(PackedMesh{}).status == ExternalGeometryResult::Status::Pending);
  CHECK(ExternalGeometryResult(makeTrianglePacked()).ready());
  // Ready with no vertices is Pending, not an empty item.
  auto shape = createX3DNode("Shape");
  setF(shape, "geometry", createX3DNode("InlineGeometry"));
  Scene scene; scene.rootNodes = {shape};
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  int calls = 0;
  MeshBuildOptions options;
  options.externalGeometryResolver = [&](const ExternalGeometryRequest &) {
    ++calls;
    ExternalGeometryResult r;
    r.status = ExternalGeometryResult::Status::Ready;
    return r;
  };
  SceneExtractor ex(ctx, scene, options);
  CHECK(ex.fullSnapshot().added.empty());
  ctx.tick(1);
  CHECK(ex.delta().added.empty());
  CHECK(calls == 2); // retried as Pending
  CHECK(ex.skippedGeometryCounts().empty());
  CHECK(ex.failedGeometryCounts().empty());
  CHECK(ex.geometryDiagnostics().empty());
}

TEST_CASE("external geom seam: a packed placement carries the same state as a built-in one") {
  // The same Shape twice in the same scopes. Only its geometry node differs.
  const std::string appearance = R"(<Appearance><Material diffuseColor='1 0 0'/>
      <GeneratedCubeMapTexture update='ALWAYS'/>
      <ComposedShader language='GLSL'>
      <ShaderPart type='VERTEX' url='"data:text/plain,void main(){}"'/><ShaderPart type='FRAGMENT' url='"data:text/plain,void main(){}"'/></ComposedShader>
      </Appearance>)";
  const auto shape = [&](const std::string &geometry) {
    return "<Shape castShadow='false' bboxDisplay='true'>" + appearance + geometry + "</Shape>";
  };
  SessionOptions options;
  options.meshOptions.externalGeometryResolver = [](const ExternalGeometryRequest &) -> ExternalGeometryResult {
    return makeTrianglePacked();
  };
  auto session = RuntimeSession::create(x3d::codec::parseDocument(
      "<X3D profile='Full' version='4.1'><Scene><DirectionalLight/><Viewport clipBoundary='0 .5 0 1'>"
      "<Transform translation='0 2 0'><ClipPlane plane='0 1 0 1'/><PointLight global='false'/><LocalFog visibilityRange='9'/>" +
      shape("<InlineGeometry url='\"mesh\"'/>") +
      shape("<TriangleSet><Coordinate point='0 0 0 1 0 0 0 1 0'/></TriangleSet>") +
      "</Transform></Viewport></Scene></X3D>"), std::move(options));
  auto &extractor = session->extractor();
  const auto ids = extractor.fullSnapshot().added;
  REQUIRE(ids.size() == 2);
  const auto &packed = extractor.item(ids[0]), &builtIn = extractor.item(ids[1]);
  REQUIRE(packed.geometry_ext.is_packed());
  REQUIRE_FALSE(builtIn.geometry_ext.is_packed());
  REQUIRE(packed.mesh != nullptr);
  CHECK(packed.mesh->positions.empty());
  CHECK(packed.worldTransform.m == builtIn.worldTransform.m);
  CHECK(packed.material.phong.diffuse == SFColor{1, 0, 0});
  CHECK(packed.material.textures.size() == builtIn.material.textures.size());
  REQUIRE(packed.shaderProgram.has_value());
  CHECK(packed.shaderProgram == builtIn.shaderProgram);
  CHECK_FALSE(packed.castShadow);
  CHECK(packed.lights == std::vector<std::size_t>{0, 1});
  CHECK(packed.lights == builtIn.lights);
  CHECK(packed.localFog == 0);
  REQUIRE(packed.clipPlanes.size == 1);
  CHECK(packed.clipPlanes.items[0].planeWorld == builtIn.clipPlanes.items[0].planeWorld);
  CHECK(packed.viewport == builtIn.viewport);
  CHECK_FALSE(packed.viewport.full());
  // Both Shapes draw a cube map, and both boxes are those of the triangle.
  std::size_t users = 0;
  for (const auto &cube : extractor.generatedCubeMaps()) users += cube.users.size();
  CHECK(users == 2);
  const auto boxes = extractor.boundingBoxDisplays();
  REQUIRE(boxes.size() == 2);
  CHECK(boxes[0].size == boxes[1].size);
  CHECK(boxes[0].center == boxes[1].center);
}

TEST_CASE("external geom seam: a new packed answer cannot alias an earlier upload on a Switch edit") {
  float x = 0;
  SessionOptions options;
  SUBCASE("scoped selection") {}
  SUBCASE("full selection walk") { options.meshOptions.scopedSelectionRefresh = false; }
  options.meshOptions.externalGeometryResolver = [&](const ExternalGeometryRequest &) {
    auto mesh = makeTrianglePacked();
    std::memcpy(mesh.attribute_data[0].data(), &x, sizeof x);
    return mesh;
  };
  auto session = RuntimeSession::create(x3d::codec::parseDocument(R"(
    <X3D profile='Full' version='4.1'><Scene>
      <Switch DEF='Choice' whichChoice='0'>
        <Group>
          <Shape><InlineGeometry DEF='G' url='"triangle"'/></Shape>
          <Transform translation='2 0 0'><Shape><InlineGeometry USE='G'/></Shape></Transform>
        </Group>
      </Switch>
    </Scene></X3D>)"), options);
  auto &ex = session->extractor();
  const auto initial = session->fullSnapshot();
  REQUIRE(initial.added.size() == 2);
  const auto first = ex.item(initial.added[0]);
  REQUIRE(first.geometry_ext.is_packed());
  CHECK(ex.item(initial.added[1]).geometry == first.geometry);
  const auto choice = session->scene().resolve("Choice");
  session->context().postEvent(choice.get(), "whichChoice", SFInt32{-1});
  session->tick(1);
  REQUIRE(session->delta().removed.size() == 2);

  x = 5; // the same URL now returns a different triangle
  session->context().postEvent(choice.get(), "whichChoice", SFInt32{0});
  session->tick(2);
  const auto next = session->delta();
  REQUIRE(next.added.size() == 2);
  const auto &second = ex.item(next.added[0]);
  REQUIRE(second.geometry_ext.is_packed());
  CHECK(ex.item(next.added[1]).geometry == second.geometry);
  CHECK(ex.item(next.added[1]).geometry_ext.packed == second.geometry_ext.packed);
  REQUIRE(second.geometry_ext.packed->attribute_data != first.geometry_ext.packed->attribute_data);
  SceneExtractor fresh(session->context(), session->scene(), options.meshOptions);
  const auto snapshot = fresh.fullSnapshot();
  REQUIRE(snapshot.added.size() == 2);
  // A host reuses the upload on a GeomId hit, including across a deselection.
  const auto &upload = first.geometry == second.geometry ? first : second;
  CHECK(upload.geometry_ext.packed->attribute_data ==
        fresh.item(snapshot.added[0]).geometry_ext.packed->attribute_data);
}

TEST_CASE("external geom seam: a Switch refreshes a packed USE outside its branch") {
  float x = 0;
  bool solid = true, ready = true;
  SessionOptions options;
  SUBCASE("scoped selection") {}
  SUBCASE("full selection walk") { options.meshOptions.scopedSelectionRefresh = false; }
  options.meshOptions.externalGeometryResolver = [&](const ExternalGeometryRequest &) {
    if (!ready) return PackedMesh{};
    auto mesh = makeTrianglePacked();
    mesh.solid = solid;
    std::memcpy(mesh.attribute_data[0].data(), &x, sizeof x);
    return mesh;
  };
  auto session = RuntimeSession::create(x3d::codec::parseDocument(R"(
    <X3D profile='Full' version='4.1'><Scene>
      <Switch DEF='Choice' whichChoice='0'>
        <Shape><InlineGeometry DEF='G' url='"triangle"'/></Shape>
      </Switch>
      <Shape DEF='Outside'><InlineGeometry USE='G'/></Shape>
    </Scene></X3D>)"), options);
  auto &ex = session->extractor();
  const auto initial = session->fullSnapshot();
  REQUIRE(initial.added.size() == 2);
  const auto survivor = initial.added.back();
  REQUIRE(ex.item(survivor).path.back() == session->scene().resolve("Outside").get());
  auto retained = ex.item(survivor);
  const auto choice = session->scene().resolve("Choice");
  double time = 0;
  const auto select = [&](int index) {
    session->context().postEvent(choice.get(), "whichChoice", SFInt32{index});
    session->tick(++time);
    return session->delta();
  };
  // Changed bytes, an identical answer, a culling-only edit, then
  // the original payload again.
  struct Answer { float x; bool solid; };
  for (auto next : {Answer{1, true}, Answer{1, true}, Answer{1, false}, Answer{0, true}}) {
    CAPTURE(next.x);
    CAPTURE(next.solid);
    const auto hide = select(-1);
    REQUIRE(hide.removed == std::vector<RenderItemId>{initial.added.front()});
    if (!hide.updatedGeometry.empty()) retained = ex.item(survivor);
    const auto previous = retained.geometry;
    const bool changed = x != next.x || solid != next.solid;
    x = next.x;
    solid = next.solid;
    const auto show = select(0);
    REQUIRE(show.added == std::vector<RenderItemId>{initial.added.front()});
    CHECK(show.removed.empty());
    if (changed) {
      CHECK(show.updatedGeometry == std::vector<RenderItemId>{survivor});
      CHECK(ex.item(survivor).geometry != previous);
    } else if (options.meshOptions.scopedSelectionRefresh) {
      CHECK(show.updatedGeometry.empty());
      CHECK(ex.item(survivor).geometry == previous);
    }
    if (!show.updatedGeometry.empty()) retained = ex.item(survivor);
    const auto &inside = ex.item(show.added.front());
    CHECK(inside.geometry == retained.geometry);
    CHECK(retained.geometry_ext.packed->solid == solid);
    CHECK(inside.geometry_ext.packed == retained.geometry_ext.packed);
    SceneExtractor fresh(session->context(), session->scene(), options.meshOptions);
    const auto snapshot = fresh.fullSnapshot();
    REQUIRE(snapshot.added.size() == 2);
    for (auto id : snapshot.added)
      CHECK(fresh.item(id).geometry_ext.packed->attribute_data == retained.geometry_ext.packed->attribute_data);
  }

  // The next answer can also be Pending. Both placements must disappear
  // until one retry can republish the shared payload.
  select(-1);
  ready = false;
  const auto pending = select(0);
  CHECK(pending.removed == std::vector<RenderItemId>{survivor});
  CHECK(pending.added.empty());
  ready = true;
  session->tick(++time);
  const auto retry = session->delta();
  REQUIRE(retry.added.size() == 2);
  CHECK(ex.item(retry.added.front()).geometry == ex.item(retry.added.back()).geometry);
}

TEST_CASE("external geom seam: a ready Switch answer restores two refused outside USEs") {
  SessionOptions options;
  bool pending = false;
  SUBCASE("scoped failed") {}
  SUBCASE("scoped pending") { pending = true; }
  SUBCASE("full failed") { options.meshOptions.scopedSelectionRefresh = false; }
  SUBCASE("full pending") { options.meshOptions.scopedSelectionRefresh = false; pending = true; }
  int tick = 0, polls = 0;
  options.meshOptions.externalGeometryResolver = [&](const ExternalGeometryRequest &) -> ExternalGeometryResult {
    if (tick >= 2 && tick <= 4) {
      if (pending) {
        if (++polls <= 3) return ExternalGeometryResult::pending();
      } else if (tick < 4) {
        return ExternalGeometryResult::failed();
      }
    }
    return makeTrianglePacked();
  };
  auto session = RuntimeSession::create(x3d::codec::parseDocument(R"(
    <X3D profile='Full' version='4.1'><Scene>
      <Switch DEF='Choice' whichChoice='0'>
        <Shape><InlineGeometry DEF='G' url='"triangle"'/></Shape>
      </Switch>
      <Shape><InlineGeometry USE='G'/></Shape>
      <Transform DEF='Move'><Shape><InlineGeometry USE='G'/></Shape></Transform>
      <Shape><Box/></Shape>
    </Scene></X3D>)"), options);
  auto &ex = session->extractor();
  const auto ids = session->fullSnapshot().added;
  REQUIRE(ids.size() == 4);
  const auto fixed = ex.item(ids[3]).mesh;
  const auto old = ex.item(ids[0]).geometry;
  const auto choice = session->scene().resolve("Choice");
  const auto step = [&](int index) {
    session->context().postEvent(choice.get(), "whichChoice", SFInt32{index});
    session->tick(++tick);
    return session->delta();
  };
  REQUIRE(step(-1).removed == std::vector<RenderItemId>{ids[0]});
  const auto refused = step(0);
  REQUIRE(refused.removed == std::vector<RenderItemId>{ids[1], ids[2]});
  CHECK(refused.added.empty());
  session->context().postEvent(session->scene().resolve("Move").get(), "translation", SFVec3f{5, 0, 0});
  const auto hidden = step(-1);
  CHECK(hidden.removed.empty());
  CHECK(hidden.added.empty());
  const auto restored = step(0);
  CHECK(restored.removed.empty());
  CHECK(restored.updatedGeometry.empty());
  CHECK(restored.updatedTransform.empty());
  CHECK(ex.item(ids[3]).mesh == fixed);
  REQUIRE(restored.added == std::vector<RenderItemId>{ids[0], ids[1], ids[2]});
  const auto &inside = ex.item(ids[0]);
  CHECK(inside.geometry != old);
  SceneExtractor fresh(session->context(), session->scene(), options.meshOptions);
  const auto snapshot = fresh.fullSnapshot();
  REQUIRE(snapshot.added.size() == 4);
  for (auto id : restored.added) {
    const auto &item = ex.item(id);
    CHECK(item.geometry == inside.geometry);
    CHECK(item.geometry_ext.packed == inside.geometry_ext.packed);
    CHECK(item.path == fresh.item(id).path);
    CHECK(item.worldTransform.m == fresh.item(id).worldTransform.m);
  }
  session->tick(++tick);
  const auto idle = session->delta();
  CHECK(idle.added.empty());
  CHECK(idle.removed.empty());
  CHECK(idle.updatedGeometry.empty());
}
