// A node chain far deeper than any parser allows (a Script can build one with
// createNode) must be destroyed without one native frame per level: generated
// node destructors hand their SFNode/MFNode children to releaseNodeRefs.
#include "RuntimeSessionDecl.hpp"
#include "X3DDocument.hpp"
#include "x3d/nodes/Group.hpp"
#include "x3d/nodes/MetadataSet.hpp"
#include "x3d/nodes/Shape.hpp"
#include "x3d/nodes/Transform.hpp"

#include "doctest/doctest.h"
#include <memory>
#include <vector>

using namespace x3d::core;
using namespace x3d::nodes;
using namespace x3d::runtime;

namespace {

// Deep enough that recursive destruction overflows an 8 MiB stack.
constexpr int kDepth = 200000;

// Root -> Group -> Group -> ... kDepth levels, alternating Group and Transform
// so both concrete classes and their shared base run the release path.
std::shared_ptr<Group> makeChain(std::weak_ptr<X3DNode> &deepest) {
  auto root = std::make_shared<Group>();
  std::shared_ptr<X3DNode> parent = root;
  for (int i = 0; i < kDepth; ++i) {
    std::shared_ptr<X3DGroupingNode> child;
    if (i % 2) child = std::make_shared<Transform>();
    else child = std::make_shared<Group>();
    std::dynamic_pointer_cast<X3DGroupingNode>(parent)->setChildren(MFNode{child});
    parent = child;
  }
  deepest = parent;
  return root;
}

} // namespace

TEST_CASE("deep chain: dropping the root destroys every level") {
  std::weak_ptr<X3DNode> deepest;
  auto root = makeChain(deepest);
  REQUIRE_FALSE(deepest.expired());
  root.reset();
  CHECK(deepest.expired());
}

TEST_CASE("deep chain: removing a subtree mid-session destroys it") {
  std::weak_ptr<X3DNode> deepest;
  auto root = makeChain(deepest);
  root->setChildren(MFNode{std::make_shared<Shape>()});
  CHECK(deepest.expired());
  REQUIRE(root->getChildren().size() == 1);
  CHECK(root->getChildren()[0]->nodeTypeName() == "Shape");
}

TEST_CASE("deep chain: SFNode links (metadata) release iteratively too") {
  auto head = std::make_shared<MetadataSet>();
  std::shared_ptr<X3DNode> parent = head;
  for (int i = 0; i < kDepth; ++i) {
    auto next = std::make_shared<MetadataSet>();
    parent->setMetadata(next);
    parent = next;
  }
  std::weak_ptr<X3DNode> deepest = parent;
  parent.reset();
  head.reset();
  CHECK(deepest.expired());
}

TEST_CASE("deep chain: a child shared elsewhere survives its parent") {
  auto kept = std::make_shared<Group>();
  {
    auto parent = std::make_shared<Group>();
    parent->setChildren(MFNode{kept, kept});
  }
  CHECK(kept.use_count() == 1);
}

// The session path a Script or host takes: attach a deep chain through the
// runtime, tick and extract, remove it with a field write, and tear down.
TEST_CASE("deep chain: a running session attaches, removes and tears down the chain") {
  for (bool removeFirst : {true, false}) {
    CAPTURE(removeFirst);
    auto root = std::make_shared<Group>();
    X3DDocument doc;
    doc.scene.rootNodes = {root};
    auto session = RuntimeSession::create(std::move(doc), SessionOptions{});
    session->tick(0);

    std::weak_ptr<X3DNode> deepest;
    auto chain = makeChain(deepest);
    REQUIRE(session->context().writeField(root.get(), "children", MFNode{chain}) ==
            FieldWriteResult::Ok);
    chain.reset();
    session->tick(0.1);
    (void)session->delta();
    REQUIRE_FALSE(deepest.expired());

    if (removeFirst) {
      REQUIRE(session->context().writeField(root.get(), "children", MFNode{}) ==
              FieldWriteResult::Ok);
      session->tick(0.2);
      (void)session->delta();
    }
    root.reset();
    session.reset();
    CHECK(deepest.expired());
  }
}
