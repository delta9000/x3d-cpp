// field_view_test.cpp — zero-copy reflection reads (ADR-0049): FieldInfo::view,
// fieldPtr<T>, FieldRef<T> and forEachChildNode.
#include "DynamicField.hpp"
#include "FieldRead.hpp"
#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/CADPart.hpp"
#include "x3d/nodes/Coordinate.hpp"
#include "x3d/nodes/MovieTexture.hpp"
#include "x3d/nodes/Script.hpp"
#include "x3d/nodes/TimeSensor.hpp"
#include "x3d/nodes/Transform.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include "doctest/doctest.h"

#include <algorithm>
#include <memory>
#include <typeinfo>
#include <vector>

using namespace x3d::runtime;
using namespace x3d::core;
using x3d::nodes::X3DNode;

namespace {
const FieldInfo &fieldNamed(const X3DNode &n, const char *name) {
  for (const auto &f : n.fields())
    if (f.x3dName == name) return f;
  FAIL("no field " << name);
  return n.fields().front();
}
} // namespace

TEST_CASE("every readable generated field has a view typed like its get") {
  std::size_t checked = 0;
  for (const auto &bound_ : x3d::nodes::X3DNodeFactory::registry()) { const auto &type = std::get<0>(bound_); const auto &create = std::get<1>(bound_); // named, not bound: clang 14 cannot capture structured bindings
    std::shared_ptr<X3DNode> n = create();
    REQUIRE(n);
    for (const auto &f : n->fields()) {
      INFO(type << "." << f.x3dName);
      CHECK(f.isViewable() == f.isReadable());
      if (!f.view) continue;
      const FieldView v = f.view(*n);
      REQUIRE(v.data);
      REQUIRE(v.type);
      CHECK(*v.type == f.get(*n).type());
      ++checked;
    }
  }
  CHECK(checked > 1000);
}

TEST_CASE("base metadata writes and reflection agree on every concrete node") {
  using Factory = x3d::nodes::X3DNodeFactory;
  const SFNode first = Factory::create("MetadataString");
  const SFNode second = Factory::create("MetadataSet");
  for (const auto &entry : Factory::registry()) {
    INFO(entry.first);
    auto node = entry.second();
    const auto &metadata = fieldNamed(*node, "metadata");
    node->setMetadata(first);
    CHECK(std::any_cast<SFNode>(metadata.get(*node)) == first);
    metadata.set(*node, second);
    CHECK(node->getMetadata() == second);
    CHECK(fieldPtr<SFNode>(*node, metadata) == &node->getMetadata());
  }
}

TEST_CASE("redeclared fields and event handlers use the inherited value") {
  using namespace x3d::nodes;
  CADPart part;
  X3DBoundedObject &bounds = part;
  bounds.setVisible(false);
  const auto &visible = fieldNamed(part, "visible");
  CHECK_FALSE(std::any_cast<SFBool>(visible.get(part)));
  visible.set(part, true);
  CHECK(bounds.getVisible());
  bounds.setBboxSizeUnchecked({1, 2, 3});
  CHECK(part.getBboxSize() == SFVec3f{1, 2, 3});

  X3DGroupingNode &group = part;
  const MFNode faces{X3DNodeFactory::create("CADFace")};
  group.setChildren(faces);
  CHECK(std::any_cast<MFNode>(fieldNamed(part, "children").get(part)) == faces);
  CHECK(CADPart::acceptableChildrenNodeTypes() == std::vector<std::string>{"CADFace"});
  MFNode received;
  group.setOnAddChildrenHandler([&](const MFNode &nodes) { received = nodes; });
  fieldNamed(part, "addChildren").set(part, faces);
  CHECK(received == faces);

  Script script;
  script.X3DUrlObject::setUrl({"first.js"});
  CHECK(script.getUrl() == MFString{"first.js"});
  script.setUrl({"second.js"});
  CHECK(script.X3DUrlObject::getUrl() == MFString{"second.js"});
}

TEST_CASE("independent interfaces on the same node share one reflected value") {
  using namespace x3d::nodes;
  MovieTexture movie;
  movie.X3DSoundNode::setDescription("caption");
  CHECK(movie.X3DTextureNode::getDescription() == "caption");
  const auto &description = fieldNamed(movie, "description");
  CHECK(std::any_cast<SFString>(description.get(movie)) == "caption");
  description.set(movie, SFString{"updated"});
  CHECK(movie.X3DTimeDependentNode::getDescription() == "updated");
  CHECK(movie.X3DUrlObject::getDescription() == "updated");
  CHECK(movie.X3DSoundNode::getDescription() == "updated");

  TimeSensor clock;
  clock.X3DSensorNode::emitIsActive(true);
  CHECK(clock.X3DTimeDependentNode::getIsActive());
  fieldNamed(clock, "isActive").set(clock, false);
  CHECK_FALSE(clock.X3DSensorNode::getIsActive());
}

TEST_CASE("fieldPtr borrows the stored member") {
  x3d::nodes::Coordinate coord;
  coord.setPoint({{1, 2, 3}, {4, 5, 6}});
  const FieldInfo &point = fieldNamed(coord, "point");
  const auto *p = fieldPtr<MFVec3f>(coord, point);
  REQUIRE(p);
  CHECK(p == &coord.getPoint());
  CHECK(p->size() == 2);
  // A write ends the borrow (ADR-0132); a new read sees the value.
  coord.setPoint({{7, 8, 9}});
  p = fieldPtr<MFVec3f>(coord, point);
  REQUIRE(p);
  CHECK(p->size() == 1);
  CHECK((*p)[0].x == 7);
}

TEST_CASE("FieldRef falls back to get() for synthesized author fields") {
  auto script = std::make_shared<x3d::nodes::Script>();
  DynamicFieldStore fields;
  fields.addAuthorField(
      script, AuthorFieldDecl{"level", X3DFieldType::SFFloat,
                              AccessType::InputOutput, std::any(0.25f)});
  bool found = false;
  for (const FieldInfo &f : fields.authorFields(*script)) {
    if (f.x3dName != "level") continue;
    found = true;
    CHECK_FALSE(f.isViewable());
    CHECK(fieldPtr<float>(*script, f) == nullptr);
    FieldRef<float> level(*script, f);
    REQUIRE(level);
    CHECK(*level == 0.25f);
  }
  CHECK(found);
  fields.erase(*script);
}

TEST_CASE("FieldRef is falsy for a write-only field") {
  x3d::nodes::Transform t;
  const FieldInfo &add = fieldNamed(t, "addChildren");
  CHECK_FALSE(add.isReadable());
  FieldRef<std::vector<std::shared_ptr<X3DNode>>> ref(t, add);
  CHECK_FALSE(ref);
}

TEST_CASE("forEachChildNode visits node children without copying them") {
  x3d::nodes::Transform t;
  auto a = x3d::nodes::X3DNodeFactory::create("Group");
  auto b = x3d::nodes::X3DNodeFactory::create("Shape");
  auto meta = x3d::nodes::X3DNodeFactory::create("MetadataString");
  t.setChildren(MFNode{a, nullptr, b});
  t.setMetadata(meta);

  std::vector<X3DNode *> seen;
  forEachChildNode(t, [&](const FieldInfo &, const std::shared_ptr<X3DNode> &c) {
    // Borrowed: no copy of the vector or the pointer, so no refcount bump.
    CHECK(c.use_count() == 2);
    seen.push_back(c.get());
  });
  REQUIRE(seen.size() == 3);  // null child skipped
  CHECK(std::count(seen.begin(), seen.end(), a.get()) == 1);
  CHECK(std::count(seen.begin(), seen.end(), b.get()) == 1);
  CHECK(std::count(seen.begin(), seen.end(), meta.get()) == 1);
}
