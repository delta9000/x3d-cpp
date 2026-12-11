// runtime/parse/tests/proto_clone_test.cpp
#include "X3DDocument.hpp"
#include "X3DProto.hpp"
#include "X3DProtoClone.hpp"
#include "X3DParse.hpp"
#include "FieldRead.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include "x3d/core/X3DReflection.hpp"
#include <any>
#include <string>
#include <unordered_set>
#include <vector>
#include "doctest/doctest.h"
using namespace x3d::core;
using namespace x3d::runtime;
using namespace x3d::nodes;

static const FieldInfo *fieldByName(const X3DNode &n, const std::string &name) {
  for (const auto &f : n.fields()) if (f.x3dName == name) return &f;
  return nullptr;
}

TEST_CASE("proto clone: deepClone keeps USE sharing and DEF names") {
  auto shape = createX3DNode("Shape");
  shape->setDEF("S");
  auto group = createX3DNode("Group");
  const FieldInfo *kids = fieldByName(*group, "children");
  CHECK((kids && kids->set));
  kids->set(*group, std::any(std::vector<std::shared_ptr<X3DNode>>{shape, shape}));

  auto clone = deepClone(group);
  CHECK((clone && clone.get() != group.get()));
  const FieldInfo *cKids = fieldByName(*clone, "children");
  auto out = std::any_cast<std::vector<std::shared_ptr<X3DNode>>>(cKids->get(*clone));
  CHECK((out.size() == 2));
  CHECK((out[0].get() == out[1].get()));      // USE sharing preserved
  CHECK((out[0].get() != shape.get()));        // a distinct clone
  CHECK((out[0]->getDEF() == "S"));            // DEF copied
}

TEST_CASE("proto clone: proto bookkeeping types default empty") {
  ProtoBody body;
  body.isConnections.push_back({nullptr, "size", "size"});
  CHECK((body.isConnections.size() == 1));

  x3d::runtime::ProtoInstance inst;
  inst.parentField = "geometry";
  CHECK((inst.parent.expired()));            // weak_ptr, empty by default

  Scene scene;
  CHECK((scene.resolvedProtoRoutes.empty()));
  CHECK((scene.protoRedirects.empty()));
  CHECK((scene.expandedSources.empty()));

  X3DDocument doc;
  CHECK((doc.protoWarnings.empty()));

  ProtoWarning w{ProtoWarning::Kind::UnresolvedExtern, "Foo", "no url resolved"};
  CHECK((w.kind == ProtoWarning::Kind::UnresolvedExtern));

}

namespace {
// True when some node reachable from `node` is its own descendant.
bool containsCycle(const X3DNode *node, std::unordered_set<const X3DNode *> &open,
                   std::unordered_set<const X3DNode *> &done) {
  if (!node || done.count(node)) return false;
  if (!open.insert(node).second) return true;
  bool found = false;
  forEachChildNode(*node, [&](const FieldInfo &, const std::shared_ptr<X3DNode> &child) {
    found = found || containsCycle(child.get(), open, done);
  });
  if (const auto *opaque = dynamic_cast<const UnknownNode *>(node))
    for (const auto &child : opaque->children)
      found = found || containsCycle(child.node.get(), open, done);
  open.erase(node);
  done.insert(node);
  return found;
}
} // namespace

// With the ProtoBody first, an interface default can USE a body node. Forwarding
// that default into the same node, directly, through an unknown node's
// children, or through a nested instance, would make the node contain itself.
TEST_CASE("proto expansion drops a forwarded value that contains its receiver") {
  const char *const defaults[] = {
      // Unknown receiving node: the default lands in its opaque children.
      "<ProtoBody><Group><Foo DEF='U'><IS><connect nodeField='x' protoField='f'/></IS></Foo>"
      "</Group></ProtoBody><ProtoInterface><field name='f' type='SFNode' "
      "accessType='initializeOnly'><TimeSensor><Foo USE='U' containerField='metadata'/>"
      "</TimeSensor></field></ProtoInterface>",
      // Known receiving node: the default lands in its children field.
      "<ProtoBody><Group DEF='U'><IS><connect nodeField='children' protoField='f'/></IS>"
      "</Group></ProtoBody><ProtoInterface><field name='f' type='MFNode' "
      "accessType='inputOutput'><Transform><Group USE='U'/></Transform></field>"
      "</ProtoInterface>",
      // Nested instance: the forwarded value would sit beneath its parent's clone.
      "<ProtoBody><Group DEF='U'><ProtoInstance name='Q'><IS><connect nodeField='h' "
      "protoField='f'/></IS></ProtoInstance></Group></ProtoBody><ProtoInterface>"
      "<field name='f' type='MFNode' accessType='inputOutput'><Transform><Group USE='U'/>"
      "</Transform></field></ProtoInterface>",
  };
  for (const char *declaration : defaults) {
    CAPTURE(declaration);
    const std::string xml =
        std::string("<X3D profile='Full' version='4.0'><Scene>"
                    "<ProtoDeclare name='Q'><ProtoInterface><field name='h' type='MFNode' "
                    "accessType='inputOutput'/></ProtoInterface><ProtoBody><Group><IS>"
                    "<connect nodeField='children' protoField='h'/></IS></Group></ProtoBody>"
                    "</ProtoDeclare><ProtoDeclare name='P'>") +
        declaration + "</ProtoDeclare><ProtoInstance name='P'/></Scene></X3D>";
    auto doc = x3d::codec::parseDocument(xml);
    REQUIRE_FALSE(doc.getScene().rootNodes.empty());
    std::unordered_set<const X3DNode *> open, done;
    for (const auto &root : doc.getScene().rootNodes)
      CHECK_FALSE(containsCycle(root.get(), open, done));
    bool dropped = false;
    for (const auto &warning : doc.protoWarnings)
      dropped = dropped || warning.detail.find("cannot contain itself") != std::string::npos;
    CHECK(dropped);
  }
}
