// Runtime primitives an out-of-process control server builds on: a retained
// ingress batch that is checked whole before anything is stored and reports a
// per-input outcome, generation-checked node identities, value observers, and
// detach notices.
#include "RuntimeSession.hpp"

#include "X3DParse.hpp"
#include "x3d/nodes/Group.hpp"
#include "x3d/nodes/Transform.hpp"
#include "doctest/doctest.h"

#include <algorithm>
#include <any>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

using namespace x3d::runtime;
using namespace x3d::runtime::extract;
using namespace x3d::core;
using x3d::nodes::X3DNode;

namespace {
const char *kScene = R"X3D(<X3D profile="Full" version="4.0"><Scene>
  <Transform DEF="A" translation="1 2 3"/>
  <Transform DEF="B"/>
  <DirectionalLight DEF="L" intensity="0.5"/>
  <Fog DEF="F" fogType="LINEAR"/>
  <PositionInterpolator DEF="P" key="0 1" keyValue="0 0 0 2 0 0"/>
  <Group DEF="G"><Transform DEF="Child"/></Group>
  <ROUTE fromNode="P" fromField="value_changed" toNode="B" toField="translation"/>
</Scene></X3D>)X3D";

std::unique_ptr<RuntimeSession> session() {
  return RuntimeSession::create(x3d::codec::parseDocument(kScene, x3d::codec::Encoding::XML));
}
X3DNode *def(RuntimeSession &s, const char *name) { return s.scene().defs.at(name).get(); }
template <class T> T read(X3DNode &n, const char *field) {
  for (const auto &f : n.fields())
    if (f.x3dName == field) return std::any_cast<T>(f.get(n));
  throw std::logic_error(field);
}
using Ingress = std::vector<X3DExecutionContext::RetainedInput>;
using Outcome = X3DExecutionContext::IngressOutcome;
} // namespace

TEST_CASE("retained ingress: a bad later input stores nothing and does not advance") {
  auto s = session();
  s->tick(0);
  const auto before = s->context().tickGeneration();
  Ingress batch{{{def(*s, "A"), "translation"}, std::any(SFVec3f{9, 9, 9})},
                {{def(*s, "L"), "intensity"}, std::any(std::string("bright"))}};
  CHECK_THROWS_AS(s->tick(1, batch), std::invalid_argument);
  CHECK(read<SFVec3f>(*def(*s, "A"), "translation") == SFVec3f{1, 2, 3});
  CHECK(s->context().tickGeneration() == before);
}

TEST_CASE("retained ingress: check rejects non-inputOutput, aliases and unknown tokens") {
  auto s = session();
  using EC = EventCascade;
  CHECK_FALSE(EC::checkRetained({{def(*s, "P"), "value_changed"}, std::any(SFVec3f{})}).empty());
  CHECK_FALSE(EC::checkRetained({{def(*s, "A"), "set_translation"}, std::any(SFVec3f{})}).empty());
  CHECK_FALSE(EC::checkRetained({{def(*s, "A"), "translation"}, std::any(1.0f)}).empty());
  CHECK_FALSE(EC::checkRetained({{def(*s, "F"), "fogType"}, std::any(std::string("FOGGY"))}).empty());
  CHECK(EC::checkRetained({{def(*s, "F"), "fogType"}, std::any(std::string("EXPONENTIAL"))}).empty());
  CHECK(EC::checkRetained({{def(*s, "A"), "translation"}, std::any(SFVec3f{})}).empty());
}

TEST_CASE("retained ingress: outcomes report applied and filtered inputs in order") {
  auto s = session();
  s->context().addInputFilter([](const FieldAddress &a, const std::any &) {
    return a.field != "intensity";
  });
  std::vector<Outcome> outcomes;
  Ingress batch{{{def(*s, "A"), "translation"}, std::any(SFVec3f{4, 5, 6})},
                {{def(*s, "L"), "intensity"}, std::any(0.9f)},
                {{def(*s, "F"), "fogType"}, std::any(std::string("EXPONENTIAL"))}};
  s->tick(0, nullptr, batch, &outcomes);
  REQUIRE(outcomes.size() == 3);
  CHECK(outcomes[0] == Outcome::Applied);
  CHECK(outcomes[1] == Outcome::Filtered);
  CHECK(outcomes[2] == Outcome::Applied);
  CHECK(read<SFVec3f>(*def(*s, "A"), "translation") == SFVec3f{4, 5, 6});
  CHECK(read<float>(*def(*s, "L"), "intensity") == doctest::Approx(0.5f));
  CHECK(def(*s, "F")->fields().size() > 0);
  for (const auto &f : def(*s, "F")->fields())
    if (f.x3dName == "fogType") CHECK(f.getEnumString(*def(*s, "F")) == "EXPONENTIAL");
}

TEST_CASE("retained ingress: a TimeSensor uses an ingress cycleInterval in the same tick") {
  auto s = RuntimeSession::create(x3d::codec::parseDocument(
      R"X3D(<X3D profile="Immersive" version="4.0"><Scene>
        <TimeSensor DEF="Clock" loop="true" cycleInterval="1"/>
      </Scene></X3D>)X3D",
      x3d::codec::Encoding::XML));
  X3DNode *clock = def(*s, "Clock");
  std::vector<float> fractions;
  s->context().observe(clock, "fraction_changed", [&](const X3DExecutionContext::FieldEvent &e) {
    fractions.push_back(std::any_cast<float>(e.value));
  });
  s->tick(0.5, Ingress{{{clock, "cycleInterval"}, std::any(2.0)}});
  REQUIRE_FALSE(fractions.empty());
  for (float f : fractions) CHECK(f == doctest::Approx(0.25f));
  CHECK(read<float>(*clock, "fraction_changed") == doctest::Approx(0.25f));
  CHECK(s->context().tickGeneration() == 1);
}

TEST_CASE("node identity: ids resolve until the node is detached, then stay dead") {
  auto s = session();
  auto &ctx = s->context();
  s->tick(0);
  X3DNode *child = def(*s, "Child");
  const NodeId id = ctx.idOf(child);
  CHECK(id);
  CHECK(ctx.idOf(child) == id);
  CHECK(ctx.nodeById(id) == child);
  CHECK(ctx.sceneNodes().count(child) == 1);

  std::vector<const X3DNode *> detached;
  const auto detachId = ctx.addNodeDetachListener([&](const X3DNode *n) { detached.push_back(n); });
  MFNode remove{s->scene().defs.at("Child")};
  CHECK(ctx.writeField(def(*s, "G"), "removeChildren", std::any(remove)) == FieldWriteResult::Ok);
  s->tick(1);
  CHECK(ctx.nodeById(id) == nullptr);
  CHECK(std::find(detached.begin(), detached.end(), child) != detached.end());
  CHECK(ctx.removeListener(detachId));
  CHECK_FALSE(ctx.removeListener(detachId));

  // A node outside the scene has no identity.
  CHECK_FALSE(ctx.idOf(child));
  // A fresh node may reuse the slot, never the old generation.
  const NodeId other = ctx.idOf(def(*s, "B"));
  CHECK(ctx.nodeById(other) == def(*s, "B"));
  CHECK_FALSE(other == id);

  // A node held only by the caller gets an identity through its shared_ptr,
  // which dies with the node.
  std::shared_ptr<X3DNode> loose = std::make_shared<x3d::nodes::Transform>();
  CHECK_FALSE(ctx.idOf(loose.get()));
  const NodeId looseId = ctx.idOf(loose);
  CHECK(ctx.nodeById(looseId) == loose.get());
  loose.reset();
  CHECK(ctx.nodeById(looseId) == nullptr);
}

TEST_CASE("field observers: values arrive for ingress, routes and writeField") {
  auto s = session();
  auto &ctx = s->context();
  std::vector<SFVec3f> seenA, seenB;
  using Event = X3DExecutionContext::FieldEvent;
  const auto idA = ctx.observe(def(*s, "A"), "set_translation", [&](const Event &e) {
    CHECK(e.field == "translation");
    CHECK(e.node == def(*s, "A"));
    CHECK(e.type() == X3DFieldType::SFVec3f);
    seenA.push_back(std::any_cast<SFVec3f>(e.value));
  });
  ctx.observe(def(*s, "B"), "translation_changed", [&](const Event &e) {
    seenB.push_back(std::any_cast<SFVec3f>(e.value));
  });
  s->tick(0, Ingress{{{def(*s, "A"), "translation"}, std::any(SFVec3f{7, 0, 0})}});
  REQUIRE(seenA.size() == 1);
  CHECK(seenA[0] == SFVec3f{7, 0, 0});

  ctx.postEvent(def(*s, "P"), "set_fraction", std::any(0.5f));
  s->tick(1);
  REQUIRE(seenB.size() == 1);
  CHECK(seenB[0].x == doctest::Approx(1.0f));

  CHECK(ctx.writeField(def(*s, "A"), "translation", std::any(SFVec3f{0, 1, 0})) == FieldWriteResult::Ok);
  CHECK(seenA.size() == 2);

  CHECK(ctx.removeListener(idA));
  CHECK_FALSE(ctx.removeListener(idA));
  CHECK(ctx.writeField(def(*s, "A"), "translation", std::any(SFVec3f{0, 2, 0})) == FieldWriteResult::Ok);
  CHECK(seenA.size() == 2);

  CHECK_THROWS_AS(ctx.observe(def(*s, "P"), "set_fraction", [](const Event &) {}),
                  std::invalid_argument);
  CHECK_THROWS_AS(ctx.observe(def(*s, "A"), "nosuch", [](const Event &) {}),
                  std::invalid_argument);
}

TEST_CASE("field observers: a Script's posted outputOnly value is observed") {
  auto s = RuntimeSession::create(x3d::codec::parseDocument(
      R"X3D(<X3D profile="Full" version="4.0"><Scene>
        <Script DEF="S"><field name="out" type="SFFloat" accessType="outputOnly"/></Script>
      </Scene></X3D>)X3D",
      x3d::codec::Encoding::XML));
  auto &ctx = s->context();
  X3DNode *script = def(*s, "S");
  std::vector<float> seen;
  ctx.observe(script, "out", [&](const X3DExecutionContext::FieldEvent &e) {
    CHECK(e.type() == X3DFieldType::SFFloat);
    seen.push_back(std::any_cast<float>(e.value));
  });
  // What a script backend does with an output: store it, then post it.
  ctx.authorFields().setValue(*script, "out", std::any(0.75f));
  ctx.postEvent(script, "out", std::any(0.75f));
  s->tick(0);
  REQUIRE(seen.size() == 1);
  CHECK(seen[0] == 0.75f);
}

TEST_CASE("field observers: removed with their node") {
  auto s = session();
  auto &ctx = s->context();
  s->tick(0);
  int calls = 0;
  const auto id = ctx.observe(def(*s, "Child"), "translation",
                              [&](const X3DExecutionContext::FieldEvent &) { ++calls; });
  MFNode remove{s->scene().defs.at("Child")};
  CHECK(ctx.writeField(def(*s, "G"), "removeChildren", std::any(remove)) == FieldWriteResult::Ok);
  s->tick(1);
  CHECK_FALSE(ctx.removeListener(id));
  CHECK(calls == 0);
}

TEST_CASE("node paths: names, Inline contexts and positions round-trip") {
  auto s = session();
  s->tick(0);
  auto named = s->pathOf(def(*s, "A"));
  REQUIRE(named);
  CHECK(named->name == "A");
  CHECK(named->contexts.empty());
  CHECK(s->findByPath(*named) == def(*s, "A"));

  // A node without a name gets a position from the roots.
  auto &group = dynamic_cast<x3d::nodes::Group &>(*def(*s, "G"));
  auto anon = std::make_shared<x3d::nodes::Transform>();
  auto kids = group.getChildren();
  kids.push_back(anon);
  group.setChildren(kids);
  auto positional = s->pathOf(anon.get());
  REQUIRE(positional);
  CHECK(positional->name.empty());
  CHECK(positional->root == 5);
  REQUIRE(positional->steps.size() == 1);
  CHECK(positional->steps[0] == NodePathStep{"children", 1});
  CHECK(s->findByPath(*positional) == anon.get());

  NodePath missing;
  missing.name = "Nope";
  CHECK(s->findByPath(missing) == nullptr);
  NodePath pastRoots;
  pastRoots.root = 99;
  CHECK(s->findByPath(pastRoots) == nullptr);
  NodePath pastChildren;
  pastChildren.root = 5;
  pastChildren.steps = {{"children", 7}};
  CHECK(s->findByPath(pastChildren) == nullptr);
  NodePath notInline;
  notInline.contexts = {"G"};
  notInline.name = "Child";
  CHECK(s->findByPath(notInline) == nullptr); // G is not an Inline
  CHECK_FALSE(s->pathOf(nullptr));
}

TEST_CASE("node paths: the text form round-trips names, contexts and positions") {
  std::string error;
  NodePath named;
  named.contexts = {"Rig", "A::B"};
  named.name = "Head$1";
  CHECK(formatNodePath(named) == "Rig::A%3A%3AB::Head%241");
  CHECK(parseNodePath(formatNodePath(named), error) == named);
  NodePath positional;
  positional.contexts = {"Rig"};
  positional.root = 3;
  positional.steps = {{"children", 1}, {"skeleton", 0}};
  CHECK(formatNodePath(positional) == "Rig::/roots/3/children/1/skeleton/0");
  CHECK(parseNodePath(formatNodePath(positional), error) == positional);
  for (const char *bad : {"", "::A", "a$b", "/roots", "/roots/01", "/roots/1/children", "A::", "%4"}) {
    error.clear();
    CHECK_FALSE(parseNodePath(bad, error));
    CHECK_FALSE(error.empty());
  }
}

TEST_CASE("node paths: a node inside a loaded Inline is named through its context") {
  const char *inner = R"X3D(<X3D profile="Full" version="4.0"><Scene>
    <Transform DEF="Head"/></Scene></X3D>)X3D";
  const char *outer = R"X3D(<X3D profile="Full" version="4.0"><Scene>
    <Inline DEF="Rig" url='"rig.x3d"'/></Scene></X3D>)X3D";
  SessionOptions options;
  options.inlineResolver = [&](const std::vector<std::string> &, const std::string &) {
    auto doc = x3d::codec::parseDocument(inner, x3d::codec::Encoding::XML);
    return std::make_shared<Scene>(std::move(doc.scene));
  };
  auto s = RuntimeSession::create(x3d::codec::parseDocument(outer, x3d::codec::Encoding::XML),
                                  std::move(options));
  s->tick(0);
  NodePath inRig;
  inRig.contexts = {"Rig"};
  inRig.name = "Head";
  X3DNode *head = s->findByPath(inRig);
  REQUIRE(head != nullptr);
  CHECK(s->context().sceneNodes().count(head) == 1);
  auto path = s->pathOf(head);
  REQUIRE(path);
  CHECK(path->contexts == std::vector<std::string>{"Rig"});
  CHECK(path->name == "Head");
}
