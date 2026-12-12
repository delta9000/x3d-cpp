#include "FieldRead.hpp"
#include "InlineExpand.hpp"
#include "RecursionLimits.hpp"
#include "X3DDocument.hpp"
#include "X3DScene.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include "x3d/core/X3DReflection.hpp"
#include "X3DParse.hpp"
#include "doctest/doctest.h"
#include <any>
#include <cstddef>
#include <memory>
#include <string>
#include <utility>
#include <vector>

using namespace x3d::runtime;
using x3d::nodes::X3DNodeFactory;
using namespace x3d::core;

// Helper: build a Scene whose single root is a DEF'd Shape (stands in for a
// loaded child asset). Returns the scene; registers the Shape under DEF "Geo".
static std::shared_ptr<Scene> makeChildScene() {
  auto s = std::make_shared<Scene>();
  auto shape = X3DNodeFactory::create("Shape");
  shape->setDEF("Geo");
  s->addRootNode(shape); // addRootNode registers the DEF in the child scope
  return s;
}

// Find a node of the given type among a node's MFNode "children", one level deep.
static X3DNode* firstChildOfType(const X3DNode& n, const std::string& type) {
  const FieldInfo* fi = x3d::runtime::findField(n, "children");
  if (!fi || !fi->get) return nullptr;
  for (auto& c : std::any_cast<std::vector<std::shared_ptr<X3DNode>>>(fi->get(n)))
    if (c && c->nodeTypeName() == type) return c.get();
  return nullptr;
}

TEST_CASE("inline expand: expandInlines mounts the child scene with DEF isolation") {
  // Parent scene: a Transform (DEF "Root") containing one Inline (url "child").
  Scene parent;
  auto root = X3DNodeFactory::create("Transform");
  root->setDEF("Root");
  auto inl = X3DNodeFactory::create("Inline");
  // set url = ["child"] via reflection
  {
    const FieldInfo* u = findField(*inl, "url");
    CHECK((u && u->set));
    u->set(*inl, std::any(std::vector<std::string>{"child"}));
  }
  // attach Inline as a child of Root
  {
    const FieldInfo* ch = findField(*root, "children");
    CHECK((ch && ch->set));
    auto kids = std::any_cast<std::vector<std::shared_ptr<X3DNode>>>(ch->get(*root));
    kids.push_back(inl);
    ch->set(*root, std::any(std::move(kids)));
  }
  parent.addRootNode(root);

  // Injected resolver: any url -> a fresh child scene.
  InlineResolver resolver = [](const std::vector<std::string>&,
                               const std::string&) { return makeChildScene(); };

  std::vector<InlineWarning> warnings;
  expandInlines(parent, resolver, "", warnings);

  CHECK(firstChildOfType(*root, "Inline") == inl.get());
  REQUIRE(parent.expandedInlineScenes.contains(inl));
  const auto &child = *parent.expandedInlineScenes.at(inl);
  REQUIRE(child.rootNodes.size() == 1);
  CHECK(child.rootNodes.front()->nodeTypeName() == "Shape");
  CHECK(child.resolve("Geo") == child.rootNodes.front());
  CHECK(parent.resolve("Geo") == nullptr);
  CHECK((warnings.empty()));
}

TEST_CASE("inline expand: parseDocument threads a custom inlineResolver") {
  // Verify that the inlineResolver parameter threads through parseDocument
  // correctly: a custom resolver should be called and its returned Scene
  // spliced in, exactly as the lower-level expandInlines path above.
  {
    // A tiny valid X3D XML document with one load=TRUE Inline.
    const std::string xml = R"(<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE X3D PUBLIC "ISO//Web3D//DTD X3D 4.0//EN"
  "https://www.web3d.org/specifications/x3d-4.0.dtd">
<X3D version="4.0" profile="Interchange">
  <Scene>
    <Inline url='"synthetic"' load="true"/>
  </Scene>
</X3D>)";

    // Custom inline resolver: returns a hand-built scene with a single Group.
    bool resolverCalled = false;
    x3d::runtime::InlineResolver customResolver =
        [&resolverCalled](const std::vector<std::string> &,
                          const std::string &) -> std::shared_ptr<x3d::runtime::Scene> {
      resolverCalled = true;
      auto s = std::make_shared<x3d::runtime::Scene>();
      s->addRootNode(X3DNodeFactory::create("Group"));
      return s;
    };

    x3d::runtime::X3DDocument doc = x3d::codec::parseDocument(
        xml, x3d::codec::Encoding::XML, "",
        x3d::codec::localFileProtoResolver, customResolver);

    CHECK((resolverCalled && "custom inlineResolver must be called by parseDocument"));
    CHECK((doc.scene.expandedInlineScenes.contains(doc.scene.rootNodes.at(0)) &&
           "parseDocument must record expanded Inlines when a custom resolver fires"));
  }
}

// Chain `depth` nested Groups under `top`; returns the innermost Group.
static std::shared_ptr<X3DNode> nestGroups(const std::shared_ptr<X3DNode> &top,
                                           std::size_t depth) {
  auto cur = top;
  for (std::size_t i = 0; i < depth; ++i) {
    auto g = X3DNodeFactory::create("Group");
    const FieldInfo *ch = findField(*cur, "children");
    ch->set(*cur, std::any(std::vector<std::shared_ptr<X3DNode>>{g}));
    cur = g;
  }
  return cur;
}

static void appendChild(X3DNode &parent, const std::shared_ptr<X3DNode> &c) {
  const FieldInfo *ch = findField(parent, "children");
  auto kids = std::any_cast<std::vector<std::shared_ptr<X3DNode>>>(ch->get(parent));
  kids.push_back(c);
  ch->set(parent, std::any(std::move(kids)));
}

static std::shared_ptr<X3DNode> makeInline() {
  auto inl = X3DNodeFactory::create("Inline");
  findField(*inl, "url")->set(*inl, std::any(std::vector<std::string>{"child"}));
  return inl;
}

TEST_CASE("inline expand: the graph walk stops at kMaxNestingDepth") {
  // the walk recurses on the native stack, so it shares the depth cap
  // of the other graph walkers. An Inline within the cap expands; one nested
  // past it is left un-expanded rather than walked.
  Scene scene;
  auto root = X3DNodeFactory::create("Group");
  scene.addRootNode(root);
  auto deepest = nestGroups(root, x3d::kMaxNestingDepth + 10);
  auto deep = makeInline();
  appendChild(*deepest, deep);
  auto shallow = makeInline(); // appended after nestGroups, which sets children
  appendChild(*root, shallow);

  InlineResolver resolver = [](const std::vector<std::string> &,
                               const std::string &) { return makeChildScene(); };
  std::vector<InlineWarning> warnings;
  expandInlines(scene, resolver, "", warnings);

  CHECK(scene.expandedInlineScenes.contains(shallow));
  CHECK_FALSE(scene.expandedInlineScenes.contains(deep));
}

TEST_CASE("inline expand: reflected field reads never throw") {
  // fieldValueAs: empty -> nullptr; matching type -> the value.
  CHECK(fieldValueAs<bool>(std::any{}) == nullptr);
  std::any urls = std::vector<std::string>{"a", "b"};
  const auto *p = fieldValueAs<std::vector<std::string>>(urls);
  REQUIRE(p != nullptr);
  CHECK(p->size() == 2);

  // enumToken: an enum field's token, the default when absent or not an enum.
  auto app = X3DNodeFactory::create("Appearance");
  CHECK(enumToken(*app, "alphaMode") == "AUTO");
  CHECK(enumToken(*app, "noSuchField", "dflt") == "dflt");
  CHECK(enumToken(*app, "material", "dflt") == "dflt"); // SFNode, not an enum
}

TEST_CASE("inline expand: a loaded Inline keeps its bounding box") {
  Scene parent;
  auto inl = X3DNodeFactory::create("Inline");
  findField(*inl, "url")->set(*inl, std::any(std::vector<std::string>{"child"}));
  findField(*inl, "bboxSize")->set(*inl, std::any(SFVec3f{2, 3, 4}));
  findField(*inl, "bboxCenter")->set(*inl, std::any(SFVec3f{1, 0, 0}));
  auto a = X3DNodeFactory::create("Transform");
  findField(*a, "children")->set(*a, std::any(std::vector<std::shared_ptr<X3DNode>>{inl}));
  parent.addRootNode(a);
  InlineResolver resolver = [&](const std::vector<std::string> &, const std::string &) {
    return makeChildScene();
  };
  std::vector<InlineWarning> warnings;
  expandInlines(parent, resolver, "", warnings);
  X3DNode *ga = firstChildOfType(*a, "Inline");
  REQUIRE(ga == inl.get());
  REQUIRE(parent.expandedInlineScenes.contains(inl));
  CHECK(std::any_cast<SFVec3f>(findField(*ga, "bboxSize")->get(*ga)) == SFVec3f{2, 3, 4});
  CHECK(std::any_cast<SFVec3f>(findField(*ga, "bboxCenter")->get(*ga)) == SFVec3f{1, 0, 0});
}
