// Budgets and cancellation for RuntimeSession, SceneExtractor and writeGlb,
// and truncation signalling (ADR-0099).
#include "GltfWriter.hpp"
#include "RecursionLimits.hpp"
#include "RuntimeSession.hpp"
#include "X3DParse.hpp"
#include "TextureExtract.hpp"
#include "extract/scene_extractor/MeshCache.hpp"

#include "doctest/doctest.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <memory>
#include <string>
#include <utility>

using namespace x3d;
using namespace x3d::runtime;

namespace {

std::string flatScene(int shapes) {
  std::string body;
  for (int i = 0; i < shapes; ++i)
    body += "<Transform translation='" + std::to_string(i) + " 0 0'><Shape><Box/></Shape></Transform>";
  return "<X3D profile='Interchange' version='4.0'><Scene>" + body + "</Scene></X3D>";
}

std::unique_ptr<RuntimeSession> session(const std::string &text, SessionOptions options = {}) {
  return RuntimeSession::create(codec::parseDocument(text, codec::Encoding::XML),
                                std::move(options));
}

template <class F> bool cancels(F &&f) {
  try {
    f();
  } catch (const OperationCancelled &) {
    return true;
  }
  return false;
}

} // namespace

TEST_CASE("render budget: light and fog walks no longer starve the geometry walk") {
  // 200 Transform/Shape/Box placements: 600 nodes per walk. One walk's worth
  // of visits used to go to light collection, then LocalFog collection, and
  // the geometry walk emitted nothing.
  SessionOptions options;
  options.meshOptions.maxWalkVisits = 700;
  auto s = session(flatScene(200), options);
  const auto frame = s->extractor().fullSnapshot();
  CHECK(frame.added.size() == 200);
  CHECK_FALSE(frame.truncated);
  CHECK_FALSE(s->extractor().budgetExceeded());
}

TEST_CASE("render budget: a walk over maxWalkVisits returns a partial, truncated view") {
  SessionOptions options;
  options.meshOptions.maxWalkVisits = 300;
  auto s = session(flatScene(200), options);
  const auto partial = s->extractor().fullSnapshot();
  CHECK_FALSE(partial.added.empty());
  CHECK(partial.added.size() < 200);
  CHECK(partial.truncated);
}

TEST_CASE("render budget: geometry over maxMeshVertices is dropped and reported") {
  SessionOptions options;
  options.meshOptions.maxMeshVertices = 10; // a Box emits 36 positions
  auto s = session(flatScene(3), options);
  const auto frame = s->extractor().fullSnapshot();
  CHECK(frame.added.empty());
  CHECK(frame.truncated);
  CHECK(s->extractor().droppedForSize() == 3); // three Box nodes
}

namespace {
std::string distinctBoxes(int count, const std::string &appearance = {}) {
  std::string body;
  for (int i = 1; i <= count; ++i)
    body += "<Shape>" + appearance + "<Box DEF='B" + std::to_string(i) + "' size='" +
            std::to_string(i) + " 1 1'/></Shape>";
  return "<X3D profile='Interchange' version='4.0'><Scene>" + body + "</Scene></X3D>";
}
} // namespace

TEST_CASE("render budget: meshes past maxSceneVertices are dropped and reported") {
  SessionOptions options;
  options.meshOptions.maxSceneVertices = 100; // two Boxes of 36 positions
  auto s = session(distinctBoxes(5), options);
  for (int pass = 0; pass < 2; ++pass) { // a new snapshot starts from nothing
    const auto frame = s->extractor().fullSnapshot();
    CHECK(frame.added.size() == 2);
    CHECK(frame.truncated);
    CHECK(s->extractor().droppedForSize() == 3);
  }

  SUBCASE("a pick meets the box of a geometry it has no room for") {
    const auto hits = s->pickAll(Ray{{0, 0.1f, 10}, {0, 0, -1}});
    CHECK(hits.hits.size() == 5);
  }
  SUBCASE("equal geometry counts once") {
    auto same = session(flatScene(50), options);
    CHECK(same->extractor().fullSnapshot().added.size() == 50);
    CHECK(same->extractor().droppedForSize() == 0);
  }
}

TEST_CASE("render budget: one huge geometry leaves the scene limit to the others") {
  SessionOptions options;
  options.meshOptions.maxMeshVertices = 1000;
  options.meshOptions.maxSceneVertices = 1000;
  auto s = session("<X3D profile='Interchange' version='4.0'><Scene>"
                   "<Shape><ElevationGrid xDimension='30' zDimension='30' height='" +
                   [] { std::string h; for (int i = 0; i < 900; ++i) h += "0 "; return h; }() +
                   "'/></Shape><Shape><Box/></Shape></Scene></X3D>", options);
  CHECK(s->extractor().fullSnapshot().added.size() == 1);
  CHECK(s->extractor().droppedForSize() == 1);
}

TEST_CASE("render budget: a rebuilt mesh gives its room back first") {
  SessionOptions options;
  options.meshOptions.maxSceneVertices = 108; // exactly three Boxes
  auto s = session(distinctBoxes(3), options);
  REQUIRE(s->extractor().fullSnapshot().added.size() == 3);
  const auto box = s->scene().resolve("B2");
  REQUIRE(box);
  for (int i = 1; i <= 20; ++i) {
    s->context().postEvent(box.get(), "size", core::SFVec3f{1, static_cast<float>(i + 1), 1});
    s->tick(i);
    const auto delta = s->extractor().delta();
    CHECK(delta.updatedGeometry.size() == 1);
    CHECK(delta.removed.empty());
    CHECK_FALSE(delta.truncated);
  }
}

TEST_CASE("render budget: texture-transformed copies count too") {
  const std::string appearance = "<Appearance><TextureTransform scale='2 2'/>"
                                 "<ImageTexture url='\"a.png\"'/></Appearance>";
  SessionOptions options;
  options.meshOptions.maxSceneVertices = 36 * 3;
  auto s = session(distinctBoxes(2, appearance), options);
  const auto frame = s->extractor().fullSnapshot();
  CHECK(frame.truncated); // Box, its copy, Box: no room for the second copy
  CHECK(frame.added.size() == 2);
  options.meshOptions.maxSceneVertices = 36 * 4;
  CHECK_FALSE(session(distinctBoxes(2, appearance), options)->extractor().fullSnapshot().truncated);
}

TEST_CASE("render budget: lights and fogs in a doubling graph do not multiply") {
  // 2^14 placements, each with a global light and a LocalFog of its own: every
  // light reaches every placement.
  std::string body = "<Transform DEF='G0'><PointLight global='true'/><LocalFog/>"
                     "<Shape><Box/></Shape></Transform>";
  for (int i = 1; i <= 14; ++i)
    body = "<Transform DEF='G" + std::to_string(i) + "'>" + body + "<Transform translation='" +
           std::to_string(1 << i) + " 0 0'><Transform USE='G" + std::to_string(i - 1) +
           "'/></Transform></Transform>";
  auto s = session("<X3D profile='Full' version='4.0'><Scene>" + body + "</Scene></X3D>");
  const auto &extractor = s->extractor();
  const auto frame = s->extractor().fullSnapshot();
  REQUIRE(frame.added.size() == 1 << 14);
  REQUIRE(extractor.snapshotLights().size() == 1 << 14);
  const auto &all = extractor.lightsOf(frame.added.front());
  CHECK(all.size() == 1 << 14);
  bool shared = true, ownFog = true;
  for (const auto id : frame.added) {
    shared = shared && &extractor.lightsOf(id) == &all;
    const auto &item = extractor.item(id);
    const auto &scope = extractor.snapshotLocalFogs().at(static_cast<std::size_t>(item.localFog)).scopePath;
    ownFog = ownFog && scope.size() + 1 == item.path.size() &&
             std::equal(scope.begin(), scope.end(), item.path.begin());
  }
  CHECK(shared);
  CHECK(ownFog);
  CHECK(s->extractor().lightFrame()->sets.size() == 1);
}

TEST_CASE("render budget: an ElevationGrid too large to tessellate is reported") {
  auto s = session("<X3D profile='Interchange' version='4.0'><Scene><Shape>"
                   "<ElevationGrid xDimension='30000' zDimension='30000' height='0 0 0 0'/>"
                   "</Shape></Scene></X3D>");
  const auto frame = s->extractor().fullSnapshot();
  CHECK(frame.added.empty());
  CHECK(frame.truncated);
  CHECK(s->extractor().droppedForSize() == 1);
}

TEST_CASE("render budget: a set cancel flag or passed deadline stops each stage") {
  const auto text = flatScene(4);
  std::atomic<bool> cancel{true};
  SessionOptions options;
  options.budget.cancel = &cancel;
  CHECK(cancels([&] { (void)session(text, options); }));

  cancel = false;
  auto s = session(text, options);
  cancel = true;
  CHECK(cancels([&] { s->tick(0.0); }));
  CHECK(cancels([&] { (void)s->extractor().fullSnapshot(); }));
  cancel = false;
  const auto frame = s->extractor().fullSnapshot();
  REQUIRE(frame.added.size() == 4);

  extract::GltfWriteOptions gltf;
  gltf.budget.cancel = &cancel;
  cancel = true;
  CHECK(cancels([&] { (void)extract::writeGlb(s->extractor(), frame.added, gltf); }));
  cancel = false;

  extract::GltfWriteOptions late;
  late.budget.deadline = std::chrono::steady_clock::now() - std::chrono::seconds(1);
  CHECK(cancels([&] { (void)extract::writeGlb(s->extractor(), frame.added, late); }));
  SessionOptions lateSession;
  lateSession.budget.deadline = late.budget.deadline;
  CHECK(cancels([&] { (void)session(text, lateSession); }));
}

TEST_CASE("render budget: writeGlb fails past maxBytes") {
  auto s = session(flatScene(4));
  const auto frame = s->extractor().fullSnapshot();
  const auto full = extract::writeGlb(s->extractor(), frame.added);
  extract::GltfWriteOptions capped;
  capped.maxBytes = full.size() - 1;
  std::string message;
  try {
    (void)extract::writeGlb(s->extractor(), frame.added, capped);
  } catch (const ParseResourceLimitError &e) {
    message = e.what();
  }
  CHECK(message.find("maxBytes") != std::string::npos);
  capped.maxBytes = full.size();
  CHECK(extract::writeGlb(s->extractor(), frame.added, capped) == full);
}

TEST_CASE("normal frames: charge shared coefficients once and reclaim expired charts") {
  extract::MeshCache cache;
  auto triangle = [] {
    auto mesh = std::make_shared<extract::MeshData>();
    mesh->positions = {{0, 0, 0}, {1, 0, 0}, {0, 1, 0}};
    mesh->indices = {0, 1, 2};
    mesh->texcoords = {{0, 0}, {1, 0}, {0, 1}};
    return mesh;
  };
  const auto limit = sizeof(core::SFVec4f);
  auto raw = triangle();
  auto other = triangle();
  extract::TextureCoordinateBake mapping{0, {}};
  mapping.transform.translationS = 16777216.0f;
  auto translated = cache.baked(nullptr, raw, {mapping}, 100);
  REQUIRE(translated != raw);
  REQUIRE(translated->texcoords[0].x == translated->texcoords[1].x);
  auto first = cache.normalFrameStream(translated, 0, limit).cached;
  REQUIRE(first);
  REQUIRE(first->size() == 1);
  CHECK(first->front().z == 1);
  CHECK(cache.normalFrameStream(raw, 0, limit).cached == first);
  auto miss = cache.normalFrameStream(other, 0, limit);
  CHECK_FALSE(miss.cached);
  REQUIRE(miss.count == 1);
  CHECK(miss.key != 0);
  CHECK(miss.key == cache.normalFrameStream(other, 0, limit).key);
  CHECK(miss.key != cache.normalFrameStream(raw, 0, limit).key);
  CHECK(cache.normalFrameStream(raw, 0, limit).key ==
        cache.normalFrameStream(translated, 0, limit).key);
  CHECK(miss[0].x == first->front().x);
  CHECK(miss[0].z == first->front().z);
  CHECK(cache.normalFrameStream(translated, 0, limit).cached == first);
  cache.evict(nullptr);
  translated.reset();
  raw.reset();
  CHECK(cache.normalFrameStream(other, 0, limit).cached);
  CHECK(cache.normalFrameStream(other, 0, limit).key == miss.key);
  CHECK(first->front().z == 1); // the independent C++ owner still has its data
  cache.clear();
  auto oversized = cache.normalFrameStream(other, 0, limit - 1);
  CHECK_FALSE(oversized.cached);
  REQUIRE(oversized.count == 1);
  CHECK(oversized.key != miss.key);
  CHECK(oversized[0].z == 1);
  CHECK(miss[0].z == 1); // still usable across a cache clear
  CHECK(cache.normalFrameStream(other, 0, limit).cached);
}

TEST_CASE("normal frames: admission order cannot change a small chart or a singular neighbor") {
  auto make = [](float width) {
    auto mesh = std::make_shared<extract::MeshData>();
    mesh->positions = {{0, 0, 0}, {1, 0, 0}, {1, 1, 0}, {0, 1, 0}};
    mesh->indices = {0, 1, 2, 0, 2, 3};
    mesh->texcoords = {{0, 0}, {width, 0}, {width, .01f}, {width / 2, .005f}};
    return mesh;
  };
  const auto a = make(.01f), b = make(-.01f);
  for (const bool reverse : {false, true}) {
    extract::MeshCache cache;
    const auto bytes = 2 * sizeof(core::SFVec4f);
    const auto first = cache.normalFrameStream(reverse ? b : a, 0, bytes);
    const auto second = cache.normalFrameStream(reverse ? a : b, 0, bytes);
    REQUIRE(first.cached);
    REQUIRE(!second.cached);
    for (const auto *stream : {&first, &second}) {
      REQUIRE(stream->count == 2);
      const auto sign = (stream == &first) != reverse ? 1.f : -1.f;
      CHECK((*stream)[0].x == sign);
      CHECK((*stream)[0].y == 0);
      CHECK((*stream)[0].z == sign);
      CHECK((*stream)[1].z == 0);
    }
    CHECK(first.cached->at(0).z == (reverse ? -1.f : 1.f));
  }
}

TEST_CASE("normal frames: uncached identity follows source and linear mapping") {
  extract::MeshCache cache;
  auto mesh = std::make_shared<extract::MeshData>();
  mesh->positions = {{0, 0, 0}, {1, 0, 0}, {0, 1, 0}};
  mesh->indices = {0, 1, 2};
  mesh->texcoords = {{0, 0}, {1, 0}, {0, 1}};
  auto original = cache.normalFrameStream(mesh, 0, 0);
  REQUIRE(!original.cached);
  REQUIRE(original.key != 0);
  extract::TextureCoordinateBake mapping{0, {}};
  mapping.transform.translationT = 16777216.f;
  auto shifted = cache.baked(nullptr, mesh, {mapping}, 100);
  CHECK(cache.normalFrameStream(shifted, 0, 0).key == original.key);
  mapping.transform.scaleS = -1;
  auto reflected = cache.baked(nullptr, mesh, {mapping}, 100);
  auto mirror = cache.normalFrameStream(reflected, 0, 0);
  CHECK(mirror.key != original.key);
  CHECK(mirror[0].z == -original[0].z);
  auto morphed = std::make_shared<extract::MeshData>(*mesh);
  morphed->positions[1].y = 1;
  CHECK(cache.normalFrameStream(morphed, 0, 0).key != original.key);
  auto edited = std::make_shared<extract::MeshData>(*mesh);
  edited->texcoords[1].y = 1;
  auto change = cache.normalFrameStream(edited, 0, 0);
  CHECK(change.key != original.key);
  CHECK(change[0].y != original[0].y);
}
