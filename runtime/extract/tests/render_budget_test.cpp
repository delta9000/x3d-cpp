// Budgets and cancellation for RuntimeSession, SceneExtractor and writeGlb,
// and truncation signalling (ADR-0099).
#include "GltfWriter.hpp"
#include "RecursionLimits.hpp"
#include "RuntimeSessionDecl.hpp"
#include "X3DParse.hpp"

#include "doctest/doctest.h"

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
