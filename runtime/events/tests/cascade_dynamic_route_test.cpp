#include "doctest/doctest.h"
// cascade_dynamic_route_test.cpp
// Regression tests for mid-cascade ROUTE mutation must not crash (no
// iterator/reference invalidation), dynamically-added routes are honored on the
// next cascade, and EventGraph::removeRoute stops delivery (dynamic rerouting,
// X3D 19775-1 §4.3.7).

#include "X3DEventCascade.hpp"
#include "X3DEventGraph.hpp"
#include "X3DExecutionContext.hpp"
#include "X3DScene.hpp"
#include "x3d/nodes/ScalarInterpolator.hpp"

#include "x3d/nodes/Transform.hpp"

#include <any>
#include <memory>
#include <string>
#include <vector>

using namespace x3d;
using namespace x3d::runtime;
using namespace x3d::core;
using namespace x3d::nodes;

namespace {
SFVec3f tr(const std::shared_ptr<Transform> &t) { return t->getTranslation(); }
bool veq(const SFVec3f &a, float x, float y, float z) {
  return a.x == x && a.y == y && a.z == z;
}

// A handler that fires mid-cascade adds a brand-new ROUTE to the very graph the
// cascade is iterating. This must not invalidate any reference held across the
// handler call (no crash/UB); the new edge is honored on the next cascade.
TEST_CASE("cascade dynamic route: mid cascade addroute no crash") {
  auto a = std::make_shared<Transform>();
  auto b = std::make_shared<Transform>();
  auto c = std::make_shared<Transform>();

  EventGraph graph;
  // Many sources fanning from a.translation, to force the routes_ map to hold
  // several buckets so a mid-iteration insert is likely to rehash/realloc.
  graph.addRoute({a.get(), "translation"}, {b.get(), "translation"});

  // Real nodes used only as distinct route-source keys to force a rehash of
  // routes_; held alive for the duration of the cascade. (Using real nodes —
  // not fake pointers — lets EventGraph dereference every key safely for
  // §4.4.2.2 alias resolution.)
  std::vector<std::shared_ptr<Transform>> fillers;
  fillers.reserve(64);
  for (int i = 0; i < 64; ++i) fillers.push_back(std::make_shared<Transform>());

  EventCascade cascade(graph);
  bool added = false;
  cascade.setFieldObserver([&](const FieldAddress &addr) {
    // When b is delivered, dynamically wire a new route b -> c. This mutates
    // the same routes_ container the cascade is mid-drain over.
    if (!added && addr.node == b.get() && addr.field == "translation") {
      added = true;
      for (int i = 0; i < 64; ++i) {
        // Insert many distinct keys to provoke a rehash of routes_.
        graph.addRoute({fillers[i].get(), "translation"},
                       {c.get(), "translation"});
      }
      graph.addRoute({b.get(), "translation"}, {c.get(), "translation"});
    }
  });

  cascade.postEvent(a.get(), "translation", std::any(SFVec3f{1, 2, 3}));
  cascade.process(); // must not crash even though the graph was mutated mid-drain

  CHECK_MESSAGE((veq(tr(b), 1, 2, 3)), ("mid-cascade mutation: b still got its value"));
  // The new b->c route was added during the cascade; X3D delivers it on the
  // next cascade, not this one.
  CHECK_MESSAGE((veq(tr(c), 0, 0, 0)), ("dynamically-added route NOT honored on current cascade"));

  // next cascade: the b->c edge is now live.
  EventCascade next(graph);
  next.postEvent(b.get(), "translation", std::any(SFVec3f{4, 5, 6}));
  next.process();
  CHECK_MESSAGE((veq(tr(c), 4, 5, 6)), ("dynamically-added route honored on next cascade"));
}

TEST_CASE("a new ROUTE cannot forward a second inputOutput value in the same timestamp") {
  Transform source, original, added;
  EventGraph graph;
  const FieldAddress output{&source, "translation"};
  const FieldAddress firstSink{&original, "translation"};
  const FieldAddress secondSink{&added, "translation"};
  graph.addRoute(output, firstSink);
  EventCascade cascade(graph);
  bool rewired = false;
  cascade.setFieldObserver([&](const FieldAddress &addr) {
    if (rewired || addr != firstSink) return;
    rewired = true;
    graph.removeRoute(output, firstSink);
    graph.addRoute(output, firstSink);
    graph.addRoute(output, secondSink);
    cascade.postEvent(&source, "set_translation", SFVec3f{2, 0, 0});
    // Nested drains still belong to the original timestamp.
    cascade.process();
  });

  cascade.postEvent(&source, "translation_changed", SFVec3f{1, 0, 0});
  cascade.process();
  CHECK(source.getTranslation() == SFVec3f{2, 0, 0});
  CHECK(original.getTranslation() == SFVec3f{1, 0, 0});
  CHECK(added.getTranslation() == SFVec3f{0, 0, 0});

  cascade.postEvent(&source, "translation", SFVec3f{3, 0, 0});
  cascade.process();
  CHECK(original.getTranslation() == SFVec3f{3, 0, 0});
  CHECK(added.getTranslation() == SFVec3f{3, 0, 0});
}

TEST_CASE("ROUTE fan-out keeps its snapshot order when the source observer rewires it") {
  for (const std::size_t fanOut : {2u, 3u}) {
    CAPTURE(fanOut);
    Transform source, first, second, third, added;
    std::vector<X3DNode *> original{&first, &second, &third};
    original.resize(fanOut);
    const FieldAddress output{&source, "rotation"};
    EventGraph graph;
    for (auto *sink : original) graph.addRoute(output, {sink, "set_rotation"});

    EventCascade cascade(graph);
    std::vector<X3DNode *> seen;
    cascade.setFieldObserver([&](const FieldAddress &address) {
      if (address == output) {
        graph.removeRoute(output, {&second, "set_rotation"});
        graph.addRoute(output, {&added, "set_rotation"});
      } else {
        seen.push_back(address.node);
      }
    });
    cascade.postEvent(&source, "set_rotation", SFRotation{0, 1, 0, 1});
    cascade.process();

    CHECK(seen == original);
    for (auto *sink : original)
      CHECK(dynamic_cast<Transform &>(*sink).getRotation().angle == 1);
    CHECK(added.getRotation().angle == 0);
  }
}

TEST_CASE("removing and reattaching a live ROUTE source keeps its timestamp guard") {
  auto source = std::make_shared<ScalarInterpolator>();
  auto sink = std::make_shared<ScalarInterpolator>();
  Scene scene;
  scene.addRootNode(source);
  scene.addRootNode(sink);
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  ctx.addRoute({source.get(), "value_changed"}, {sink.get(), "set_fraction"});
  std::vector<float> inputs;
  sink->setOnSet_fractionHandler([&](const SFFloat &value) {
    inputs.push_back(value);
    if (inputs.size() != 1) return;
    REQUIRE(ctx.removeRootNode(scene, source.get()));
    REQUIRE(ctx.addRootNode(scene, source));
    REQUIRE(ctx.postEvent(source.get(), "value_changed", .5f) == FieldWriteResult::Ok);
    ctx.process();
  });

  REQUIRE(ctx.postEvent(source.get(), "value_changed", .25f) == FieldWriteResult::Ok);
  ctx.tick(1.0);
  CHECK(inputs == std::vector<float>{.25f});
  CHECK(source->getValue_changed() == .25f);

  REQUIRE(ctx.postEvent(source.get(), "value_changed", .75f) == FieldWriteResult::Ok);
  ctx.tick(2.0);
  CHECK(inputs == std::vector<float>{.25f, .75f});
  CHECK(source->getValue_changed() == .75f);
}

TEST_CASE("recurring routes admit the first output in the current timestamp's order") {
  ScalarInterpolator a, b, sink;
  EventGraph graph;
  for (auto *source : {&a, &b})
    graph.addRoute({source, "value_changed"}, {&sink, "set_fraction"});
  EventCascade cascade(graph);
  std::vector<float> inputs;
  sink.setOnSet_fractionHandler([&](const SFFloat &value) { inputs.push_back(value); });

  for (auto *first : {&a, &b, &b, &a}) {
    auto *second = first == &a ? &b : &a;
    const float x = first == &a ? .25f : .75f;
    inputs.clear();
    cascade.beginTimestamp();
    cascade.postOutputEvent(first, "value_changed", x);
    CHECK(cascade.process(false) == 2);
    cascade.postOutputEvent(second, "value_changed", 1.f - x);
    cascade.postOutputEvent(first, "value_changed", 0.f);
    CHECK(cascade.process(false) == 1);
    CHECK(inputs == std::vector<float>{x, 1.f - x});
    CHECK(first->getValue_changed() == x);
  }
}

// removeRoute stops delivery along that edge.
TEST_CASE("cascade dynamic route: remove route stops delivery") {
  auto a = std::make_shared<Transform>();
  auto b = std::make_shared<Transform>();

  EventGraph graph;
  graph.addRoute({a.get(), "translation"}, {b.get(), "translation"});
  CHECK_MESSAGE((graph.routeCount() == 1), ("route registered"));

  graph.removeRoute({a.get(), "translation"}, {b.get(), "translation"});
  CHECK_MESSAGE((graph.routeCount() == 0), ("removeRoute removed the edge"));

  EventCascade cascade(graph);
  cascade.postEvent(a.get(), "translation", std::any(SFVec3f{9, 9, 9}));
  cascade.process();
  CHECK_MESSAGE((veq(tr(a), 9, 9, 9)), ("source still set"));
  CHECK_MESSAGE((veq(tr(b), 0, 0, 0)), ("removed route delivers nothing to sink"));
}

TEST_CASE("removing nodes preserves ROUTEs from other nodes and fields") {
  Transform source, otherSource, removed, sink;
  EventGraph graph;
  const FieldAddress translation{&source, "translation"};
  const FieldAddress rotation{&source, "rotation"};
  const FieldAddress destination{&sink, "translation"};
  graph.addRoute(translation, {&removed, "set_translation"});
  graph.addRoute({&removed, "translation_changed"}, destination);
  graph.addRoute({&otherSource, "translation_changed"}, destination);
  graph.addRoute(rotation, {&sink, "set_rotation"});
  graph.addRoute({&source, "rotation_changed"}, {&sink, "rotation"});
  REQUIRE(graph.routeCount() == 4);

  graph.removeNodes({&removed});
  CHECK(graph.routeCount() == 2);
  CHECK(graph.sinks(translation).empty());
  CHECK(graph.sinks({&removed, "translation"}).empty());

  EventCascade cascade(graph);
  cascade.postEvent(&source, "set_translation", SFVec3f{1, 2, 3});
  cascade.postEvent(&source, "set_rotation", SFRotation{0, 1, 0, 1});
  cascade.process();
  CHECK(removed.getTranslation() == SFVec3f{});
  CHECK(sink.getRotation().angle == 1);

  cascade.postEvent(&otherSource, "set_translation", SFVec3f{4, 5, 6});
  cascade.process();
  CHECK(sink.getTranslation() == SFVec3f{4, 5, 6});
}

TEST_CASE("queued aliases still route in order after a sparse timestamp") {
  EventGraph graph;
  EventCascade cascade(graph);
  Transform sources[12];
  Transform destination;
  graph.addRoute({&sources[9], "translation"}, {&destination, "set_translation"});
  for (auto &node : sources) cascade.postEvent(&node, "translation", SFVec3f{});
  cascade.process();

  cascade.postEvent(&sources[0], "translation", SFVec3f{});
  cascade.process();
  std::vector<X3DNode *> writes;
  cascade.setFieldObserver([&](const FieldAddress &address) { writes.push_back(address.node); });
  cascade.postEvent(&sources[9], "set_translation", SFVec3f{9, 0, 0});
  cascade.postEvent(&sources[1], "translation", SFVec3f{1, 0, 0});
  CHECK(cascade.process() == 3);
  CHECK(writes == std::vector<X3DNode *>{&sources[9], &sources[1], &destination});
  CHECK(destination.getTranslation() == SFVec3f{9, 0, 0});
}

TEST_CASE("rebinding a repeated inputOnly source preserves fired edges") {
  ScalarInterpolator source, original, added;
  const FieldAddress input{&source, "set_fraction"};
  EventGraph graph;
  graph.addRoute(input, {&original, "set_fraction"});
  EventCascade cascade(graph);
  std::vector<float> first, second;
  original.setOnSet_fractionHandler([&](float value) { first.push_back(value); });
  added.setOnSet_fractionHandler([&](float value) { second.push_back(value); });

  cascade.postEvent(&source, "set_fraction", .25f);
  cascade.process();
  EventGraph replacement;
  replacement.addRoute(input, {&original, "set_fraction"});
  replacement.addRoute(input, {&added, "set_fraction"});
  graph = replacement;
  cascade.postEvent(&source, "set_fraction", .5f);
  cascade.process(false);
  CHECK(first == std::vector<float>{.25f});
  CHECK(second == std::vector<float>{.5f});

  graph.clear();
  cascade.postEvent(&source, "set_fraction", .75f);
  CHECK(cascade.process() == 1);
  CHECK(first.size() == 1);
  CHECK(second.size() == 1);
}

} // namespace

