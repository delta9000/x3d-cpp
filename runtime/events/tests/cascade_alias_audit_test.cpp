#include "doctest/doctest.h"
// cascade_alias_audit_test.cpp
// Audit-cascade: validates that the event cascade engine correctly
// resolves inputOutput field aliases per ISO/IEC 19775-1 §4.4.2.2.
// An inputOutput field named `xxx` can be addressed as:
//   - `set_xxx`    (input side alias)
//   - `xxx_changed` (output side alias)
// The EventGraph must store routes normalized, and EventCascade::deliver +
// the per-field cap must also normalize so that alias and canonical name
// share the same field identity within a timestamp.

#include "X3DEventCascade.hpp"
#include "X3DEventGraph.hpp"

#include "x3d/nodes/PositionInterpolator.hpp"
#include "x3d/nodes/Transform.hpp"

#include <any>
#include <memory>
#include <string>

using namespace x3d;
using namespace x3d::runtime;
using namespace x3d::core;
using namespace x3d::nodes;

namespace {
SFVec3f tr(const std::shared_ptr<Transform> &t) { return t->getTranslation(); }
bool veq(const SFVec3f &a, float x, float y, float z) {
  return a.x == x && a.y == y && a.z == z;
}

// input side alias `set_xxx` on an inputOutput field must route correctly.
TEST_CASE("cascade alias audit: set alias routes") {
  auto a = std::make_shared<Transform>();
  auto b = std::make_shared<Transform>();

  EventGraph graph;
  graph.addRoute({a.get(), "translation"}, {b.get(), "set_translation"});

  EventCascade cascade(graph);
  cascade.postEvent(a.get(), "translation", std::any(SFVec3f{1, 2, 3}));
  cascade.process();

  CHECK_MESSAGE((veq(tr(b), 1, 2, 3)), ("set_translation alias: route to inputOutput field via alias"));
}

// output side alias `xxx_changed` on an inputOutput field must route correctly.
TEST_CASE("cascade alias audit: changed alias routes") {
  auto a = std::make_shared<Transform>();
  auto b = std::make_shared<Transform>();

  EventGraph graph;
  graph.addRoute({a.get(), "translation_changed"}, {b.get(), "translation"});

  EventCascade cascade(graph);
  cascade.postEvent(a.get(), "translation_changed", std::any(SFVec3f{4, 5, 6}));
  cascade.process();

  CHECK_MESSAGE((veq(tr(b), 4, 5, 6)), ("translation_changed alias: route from inputOutput field via alias"));
}

// When both route endpoints use aliases they should still resolve correctly.
TEST_CASE("cascade alias audit: both aliases") {
  auto a = std::make_shared<Transform>();
  auto b = std::make_shared<Transform>();

  EventGraph graph;
  graph.addRoute({a.get(), "set_translation"}, {b.get(), "set_translation"});

  EventCascade cascade(graph);
  cascade.postEvent(a.get(), "set_translation", std::any(SFVec3f{7, 8, 9}));
  cascade.process();

  CHECK_MESSAGE((veq(tr(b), 7, 8, 9)), ("both_aliases: set_xxx -> set_xxx resolves to canonical field"));
}

// The per-field cap  must treat alias and canonical name as the same
// field so a ROUTE to the canonical name does not re-deliver after a seed
// posted via the alias.
TEST_CASE("cascade alias audit: alias per field cap") {
  auto a = std::make_shared<Transform>();
  auto b = std::make_shared<Transform>();

  EventGraph graph;
  graph.addRoute({a.get(), "translation"}, {b.get(), "translation"});

  EventCascade cascade(graph);
  // Seed B directly via alias.  seed is exempt from the cap but still marks
  // the field produced under the normalized name.
  cascade.postEvent(b.get(), "set_translation", std::any(SFVec3f{2, 2, 2}));
  // Seed A normally; its fan-out to b.translation must be dropped because
  // b.translation was already produced this timestamp.
  cascade.postEvent(a.get(), "translation", std::any(SFVec3f{1, 1, 1}));
  cascade.process();

  CHECK_MESSAGE((veq(tr(a), 1, 1, 1)), ("alias cap: source a seeded successfully"));
  CHECK_MESSAGE((veq(tr(b), 2, 2, 2)), ("alias cap: b kept seed value (route dropped because field already produced)"));
}

// removeRoute must accept aliases and remove the matching normalized route.
TEST_CASE("cascade alias audit: remove alias route") {
  auto a = std::make_shared<Transform>();
  auto b = std::make_shared<Transform>();

  EventGraph graph;
  graph.addRoute({a.get(), "set_translation"}, {b.get(), "set_translation"});
  CHECK_MESSAGE((graph.routeCount() == 1), ("remove_alias: route registered"));

  graph.removeRoute({a.get(), "translation"}, {b.get(), "translation"});
  CHECK_MESSAGE((graph.routeCount() == 0), ("remove_alias: canonical name removed alias-normalized route"));

  graph.addRoute({a.get(), "translation"}, {b.get(), "translation"});
  graph.removeRoute({a.get(), "set_translation"}, {b.get(), "set_translation"});
  CHECK_MESSAGE((graph.routeCount() == 0), ("remove_alias: alias removed canonical-normalized route"));
}

// Aliases on non-inputOutput fields must not be resolved (no false match).
TEST_CASE("cascade alias audit: alias no false match") {
  auto interp = std::make_shared<PositionInterpolator>();

  // PositionInterpolator has inputOnly "set_fraction" and outputOnly
  // "value_changed". Neither is inputOutput, so aliases should not map.
  // We test this by calling resolveFieldAlias directly.
  std::string r1 = resolveFieldAlias(interp.get(), "set_fraction");
  CHECK_MESSAGE((r1 == "set_fraction"), ("no_false_match: inputOnly set_fraction stays canonical"));

  std::string r2 = resolveFieldAlias(interp.get(), "fraction_changed");
  CHECK_MESSAGE((r2 == "fraction_changed"), ("no_false_match: outputOnly fraction_changed stays canonical"));

  // set_xxx prefix on an inputOnly field should not strip the prefix
  // (there is no inputOutput "fraction" to map to).
  std::string r3 = resolveFieldAlias(interp.get(), "set_fraction");
  CHECK_MESSAGE((r3 == "set_fraction"), ("no_false_match: no spurious set_ stripping for inputOnly"));

  // xxx_changed suffix on an outputOnly field should not strip the suffix.
  std::string r4 = resolveFieldAlias(interp.get(), "value_changed");
  CHECK_MESSAGE((r4 == "value_changed"), ("no_false_match: no spurious _changed stripping for outputOnly"));
}

} // namespace


// X3D §10.2.1: addChildren appends (ignoring nodes already present),
// removeChildren removes, and the new children value fans out to ROUTEs from
// children_changed within the same cascade.
TEST_CASE("addChildren and removeChildren edit children and emit children_changed") {
  EventGraph graph;
  EventCascade cascade(graph);
  auto source = std::make_shared<Transform>();
  auto mirror = std::make_shared<Transform>();
  auto a = std::make_shared<Transform>();
  auto b = std::make_shared<Transform>();
  source->setChildren({a});
  graph.addRoute({source.get(), "children_changed"}, {mirror.get(), "set_children"});
  cascade.postEvent(source.get(), "addChildren", std::any(MFNode{a, b}));
  cascade.postEvent(source.get(), "removeChildren", std::any(MFNode{a}));
  cascade.process();
  REQUIRE(source->getChildren().size() == 1);
  CHECK((source->getChildren()[0] == b));
  REQUIRE(mirror->getChildren().size() == 1);
  CHECK((mirror->getChildren()[0] == b));
}

TEST_CASE("addChildren appends several new nodes in event order") {
  // §10.2.1/prose/14: children Q, L, S receiving addChildren (A, L, Z)
  // yields Q, L, S, A, Z — new identities appended in event order,
  // duplicates ignored in place.
  EventGraph graph;
  EventCascade cascade(graph);
  auto source = std::make_shared<Transform>();
  auto q = std::make_shared<Transform>();
  auto l = std::make_shared<Transform>();
  auto s = std::make_shared<Transform>();
  auto a = std::make_shared<Transform>();
  auto z = std::make_shared<Transform>();
  source->setChildren({q, l, s});
  cascade.postEvent(source.get(), "addChildren", std::any(MFNode{a, l, z}));
  cascade.process();
  const auto &kids = source->getChildren();
  REQUIRE(kids.size() == 5);
  CHECK((kids[0] == q));
  CHECK((kids[1] == l));
  CHECK((kids[2] == s));
  CHECK((kids[3] == a));
  CHECK((kids[4] == z));
}
