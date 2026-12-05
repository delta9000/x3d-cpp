// Lazy mesh materialization, caching, and Pending behavior.
#include "doctest/doctest.h"
#include "ExternalGeometry.hpp"
#include "ExternalGeometryResolver.hpp"

#include "AssetResolver.hpp"
#include "MeshBuilder.hpp"
#include "x3d/nodes/X3DNode.hpp"
#include "PackedMesh.hpp"
#include "RenderItem.hpp"
#include "SceneExtractor.hpp"
#include "X3DDocument.hpp"          // inline Scene::addRootNode definition
#include "X3DExecutionContext.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include "X3DScene.hpp"

#include <any>
#include <cstdint>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

using namespace x3d::core;
using namespace x3d::nodes;
using namespace x3d::runtime;
using namespace x3d::runtime::extract;
using x3d::runtime::ext::ExternalGeometry;
using x3d::runtime::ext::makeExternalGeometryResolver;

// helpers
static void setF(const std::shared_ptr<X3DNode>& n, const char* nm, std::any v) {
    for (auto& f : n->fields())
        if (f.x3dName == nm && f.set) { f.set(*n, std::move(v)); return; }
    REQUIRE((false && "field not found"));
}
static void addChild(const std::shared_ptr<X3DNode>& p,
                     const std::shared_ptr<X3DNode>& c) {
    for (auto& f : p->fields())
        if (f.x3dName == "children" && f.set) {
            auto k = std::any_cast<std::vector<std::shared_ptr<X3DNode>>>(f.get(*p));
            k.push_back(c);
            f.set(*p, std::any(std::move(k)));
            return;
        }
    REQUIRE((false && "children field not found"));
}

// Build a binary STL with two triangles. Known v0 of triangle 0 = (1,2,3).
static std::vector<std::uint8_t> makeTwoTriangleStl() {
    const std::uint32_t N = 2;
    std::vector<std::uint8_t> buf(84 + N * 50, 0);
    std::memcpy(buf.data() + 80, &N, sizeof(std::uint32_t));

    auto writeFloat = [&](std::size_t off, float v) {
        std::memcpy(buf.data() + off, &v, sizeof(float));
    };
    // Triangle records start at offset 84; each 50 bytes:
    // [normal(3f)] [v0(3f)] [v1(3f)] [v2(3f)] [attr(u16)]
    // Triangle 0
    std::size_t r0 = 84;
    writeFloat(r0 + 0, 0); writeFloat(r0 + 4, 0); writeFloat(r0 + 8, 1);    // normal
    writeFloat(r0 + 12, 1); writeFloat(r0 + 16, 2); writeFloat(r0 + 20, 3); // v0 = (1,2,3)
    writeFloat(r0 + 24, 4); writeFloat(r0 + 28, 0); writeFloat(r0 + 32, 0); // v1
    writeFloat(r0 + 36, 0); writeFloat(r0 + 40, 5); writeFloat(r0 + 44, 0); // v2
    // Triangle 1
    std::size_t r1 = 84 + 50;
    writeFloat(r1 + 0, 0); writeFloat(r1 + 4, 1); writeFloat(r1 + 8, 0);    // normal
    writeFloat(r1 + 12, 0); writeFloat(r1 + 16, 0); writeFloat(r1 + 20, 0); // v0
    writeFloat(r1 + 24, 1); writeFloat(r1 + 28, 1); writeFloat(r1 + 32, 1); // v1
    writeFloat(r1 + 36, 2); writeFloat(r1 + 40, 2); writeFloat(r1 + 44, 2); // v2
    return buf;
}

// Read a Position float3 out of a PackedMesh at vertex index `vi`.
static void readPosition(const PackedMesh& m, std::uint32_t vi,
                         float& x, float& y, float& z) {
    REQUIRE((m.has(VertexAttrib::Position)));
    const VertexBufferView& pv =
        m.attribute_views[static_cast<std::uint8_t>(VertexAttrib::Position)];
    const std::uint8_t* base = pv.data_ptr(m.attribute_data);
    const std::size_t off = static_cast<std::size_t>(vi) * 3u * sizeof(float);
    std::memcpy(&x, base + off + 0, 4);
    std::memcpy(&y, base + off + 4, 4);
    std::memcpy(&z, base + off + 8, 4);
}

// Build a Scene: Group -> Shape -> geometry = ExternalGeometry(url).
static std::shared_ptr<X3DNode> makeExtGeomShapeScene(const std::string& url) {
    auto root = createX3DNode("Group");
    auto shape = createX3DNode("Shape");
    auto eg = std::make_shared<ExternalGeometry>();
    eg->setUrl(MFString{url});
    setF(shape, "geometry", std::any(std::shared_ptr<X3DNode>(eg)));
    addChild(root, shape);
    return root;
}

TEST_CASE("ExternalGeometry through SceneExtractor") {
    const std::vector<std::uint8_t> stlBytes = makeTwoTriangleStl();
    const std::uint32_t expectedVerts = 2u * 3u; // N*3

    SUBCASE("STL bytes are packed once and then cached") {
        // (1) packed + (2) cache
        int byteCalls = 0;
        AssetResolver stub = [&](const std::string& url, AssetKind kind)
            -> AssetResult {
            REQUIRE((kind == AssetKind::ExternalGeometry));
            if (url == "m.stl") {
                ++byteCalls;
                return AssetResult::makeReady(stlBytes);
            }
            return AssetResult::makeFailed();
        };

        MeshBuildOptions opts;
        opts.externalGeometryResolver = makeExternalGeometryResolver(stub);

        auto root = makeExtGeomShapeScene("m.stl");
        Scene scene;
        scene.addRootNode(root);
        X3DExecutionContext ctx;
        ctx.buildSceneGraph(scene);

        SceneExtractor ex(ctx, scene, opts);

        // First extract → materialize.
        auto snap = ex.fullSnapshot();
        REQUIRE((snap.added.size() == 1 && "expected one Packed RenderItem"));
        const RenderItem& item = ex.item(snap.added[0]);
        REQUIRE((item.geometry_ext.is_packed() && "geometry_ext.kind must be Packed"));

        const PackedMesh& m = *item.geometry_ext.packed;
        REQUIRE((m.vertex_count == expectedVerts && "vertex_count must be N*3"));

        // Known position: triangle 0 vertex 0 = (1,2,3).
        float x, y, z;
        readPosition(m, 0, x, y, z);
        REQUIRE((x == 1.0f && y == 2.0f && z == 3.0f && "v0 position must read back"));

        REQUIRE((byteCalls == 1 && "first extract must fetch bytes exactly once"));

        // (2) cache — second extract must not re-fetch (cache hit).
        SceneExtractor ex2(ctx, scene, opts);
        auto snap2 = ex2.fullSnapshot();
        REQUIRE((snap2.added.size() == 1 && "second extract still emits the item"));
        REQUIRE((ex2.item(snap2.added[0]).geometry_ext.is_packed()));
        REQUIRE((byteCalls == 1 && "second extract must reuse cache — no new fetch"));
    }

    SUBCASE("a url that never resolves emits no item") {
        // (3) pending / skip
        AssetResolver pendingStub = [&](const std::string& /*url*/, AssetKind)
            -> AssetResult {
            return AssetResult::makePending(); // never resolves
        };

        MeshBuildOptions opts;
        opts.externalGeometryResolver = makeExternalGeometryResolver(pendingStub);

        auto root = makeExtGeomShapeScene("missing.stl");
        Scene scene;
        scene.addRootNode(root);
        X3DExecutionContext ctx;
        ctx.buildSceneGraph(scene);

        SceneExtractor ex(ctx, scene, opts);
        auto snap = ex.fullSnapshot();
        REQUIRE((snap.added.empty() && "unresolvable url → Pending → no Packed item"));
        CHECK(ex.skippedGeometryCounts().empty());
        CHECK(ex.failedGeometryCounts().empty());
    }

    SUBCASE("a failed fetch and a non-STL url are counted, not silent") {
        AssetResolver failing = [](const std::string&, AssetKind) {
            return AssetResult::makeFailed();
        };
        MeshBuildOptions opts;
        opts.externalGeometryResolver = makeExternalGeometryResolver(failing);
        for (const char* url : {"gone.stl", "model.ply"}) {
            CAPTURE(url);
            auto root = makeExtGeomShapeScene(url);
            Scene scene;
            scene.addRootNode(root);
            X3DExecutionContext ctx;
            ctx.buildSceneGraph(scene);
            SceneExtractor ex(ctx, scene, opts);
            CHECK(ex.fullSnapshot().added.empty());
            const bool stl = std::string(url).ends_with(".stl");
            const auto& counts = stl ? ex.failedGeometryCounts() : ex.skippedGeometryCounts();
            CHECK(counts.at("ExternalGeometry") == 1);
        }
    }
}

TEST_CASE("The contextual STL resolver walks authored candidates in order") {
    const auto stlBytes = makeTwoTriangleStl();
    ExternalGeometry node;
    node.setDEF("Panel");
    node.setUrl({"", "panel.ply", "missing.stl", "broken.stl", "panel.STL", "unused.stl"});
    const auto resolve = makeExternalGeometryResolver();
    std::vector<ResourceRequest> calls;
    const ResourceResolver fetch = [&](const ResourceRequest& candidate) -> AssetResult {
        calls.push_back(candidate);
        if (candidate.url == "missing.stl") return AssetResult::makeFailed();
        if (candidate.url == "broken.stl") return AssetResult::makeReady({0});
        return AssetResult::makeReady(stlBytes);
    };
    const ExternalGeometryRequest request{&node, "scenes/room", fetch};

    REQUIRE(resolve(request).ready());
    REQUIRE(calls.size() == 3);
    CHECK(calls[0].url == "missing.stl");
    CHECK(calls[1].url == "broken.stl");
    CHECK(calls[2].url == "panel.STL");
    for (std::size_t i = 0; i < calls.size(); ++i) {
        CHECK(calls[i].baseUrl == request.baseUrl);
        CHECK(calls[i].kind == AssetKind::ExternalGeometry);
        CHECK(calls[i].source == &node);
        CHECK(calls[i].field == "url");
        CHECK(calls[i].candidate == i + 2);
        CHECK(calls[i].candidates == 6);
    }

    node.setUrl({"panel.STL"});
    bool checkedPolicy = false;
    const auto refused = resolve({&node, request.baseUrl, [&](const ResourceRequest& candidate) {
        CHECK(candidate.url == "panel.STL");
        checkedPolicy = true;
        return AssetResult::makeFailed();
    }});
    CHECK(checkedPolicy);
    CHECK(refused.status == ExternalGeometryResult::Status::Failed);
    CHECK(refused.diagnostic.reason == ResourceDiagnostic::Reason::Unresolved);
}

TEST_CASE("A Pending STL candidate takes priority over later candidates") {
    ExternalGeometry node;
    node.setUrl({"first.stl", "second.stl"});
    const auto resolve = makeExternalGeometryResolver();
    std::vector<std::string> calls;
    bool ready = false;
    const ExternalGeometryRequest request{&node, "scenes/room",
        [&](const ResourceRequest& candidate) {
            calls.push_back(candidate.url);
            return ready ? AssetResult::makeReady(makeTwoTriangleStl())
                         : AssetResult::makePending();
        }};

    CHECK(resolve(request).status == ExternalGeometryResult::Status::Pending);
    REQUIRE(calls.size() == 1);
    CHECK(calls[0] == "first.stl");
    ready = true;
    CHECK(resolve(request).status == ExternalGeometryResult::Status::Ready);
    REQUIRE(calls.size() == 2);
    CHECK(calls[1] == "first.stl");
}

TEST_CASE("The contextual STL resolver identifies why its candidates refused") {
    using Reason = ResourceDiagnostic::Reason;
    using Status = ExternalGeometryResult::Status;
    ExternalGeometry node;
    node.setDEF("Panel");
    const auto resolve = makeExternalGeometryResolver();
    const ExternalGeometryRequest request{&node, "scenes/room",
        [](const ResourceRequest& candidate) {
            return candidate.url == "broken.stl" ? AssetResult::makeReady({})
                                                 : AssetResult::makeFailed();
        }};
    auto status = Status::Failed;
    auto reason = Reason::Unresolved;
    std::string url;

    SUBCASE("no authored candidate") {
        node.setUrl({"", ""});
    }
    SUBCASE("unsupported format") {
        node.setUrl({"", "panel.ply"});
        status = Status::Unsupported;
        reason = Reason::Unsupported;
        url = "panel.ply";
    }
    SUBCASE("STL bytes unavailable") {
        node.setUrl({"panel.ply", "missing.stl"});
        url = "missing.stl";
    }
    SUBCASE("malformed STL bytes") {
        node.setUrl({"missing.stl", "broken.stl", "panel.ply"});
        reason = Reason::Malformed;
        url = "broken.stl";
    }

    const auto result = resolve(request);
    CHECK(result.status == status);
    CHECK(result.diagnostic.reason == reason);
    CHECK(result.diagnostic.nodeType == "ExternalGeometry");
    CHECK(result.diagnostic.nodeDEF == "Panel");
    CHECK(result.diagnostic.field == "url");
    CHECK(result.diagnostic.url == url);
    CHECK(result.diagnostic.sourceUrl == request.baseUrl);
}

TEST_CASE("The STL cache keys meshes by base url as well as the authored url") {
    const auto stlBytes = makeTwoTriangleStl();
    ExternalGeometry node;
    node.setUrl({"model.stl"});
    x3d::runtime::ext::external_geometry_detail::Cache cache;
    std::vector<std::string> fetchedBases;
    const ResourceResolver fetch = [&](const ResourceRequest& candidate) -> AssetResult {
        fetchedBases.push_back(candidate.baseUrl);
        return AssetResult::makeReady(stlBytes);
    };
    using x3d::runtime::ext::external_geometry_detail::resolveStl;
    REQUIRE(resolveStl({&node, "scenes/a", fetch}, &cache).ready());
    REQUIRE(resolveStl({&node, "scenes/a", fetch}, &cache).ready());
    REQUIRE(resolveStl({&node, "scenes/b", fetch}, &cache).ready());
    // The second request under scenes/a hits the cache; scenes/b names another file.
    REQUIRE(fetchedBases.size() == 2);
    CHECK(fetchedBases[0] == "scenes/a");
    CHECK(fetchedBases[1] == "scenes/b");
}
