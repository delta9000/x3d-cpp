#include "DirtyTracker.hpp"
#include "doctest/doctest.h"
using namespace x3d::runtime;

TEST_CASE("dirty tracker: flags OR together and each node is listed once") {
  DirtyTracker d;
  int a = 0, b = 0; // stand-ins for node identities (only the pointer matters)
  const X3DNode* na = reinterpret_cast<const X3DNode*>(&a);
  const X3DNode* nb = reinterpret_cast<const X3DNode*>(&b);

  CHECK((d.flags(na) == DirtyNone));
  CHECK((d.changedNodes().empty()));

  d.markDirty(na, DirtyLocalTransform);
  CHECK((d.flags(na) == DirtyLocalTransform));
  CHECK((d.changedNodes().size() == 1 && d.changedNodes()[0] == na));

  // OR-ing more flags onto the same node does not duplicate it in the list
  d.markDirty(na, DirtyWorldTransform);
  CHECK((d.flags(na) == (DirtyLocalTransform | DirtyWorldTransform)));
  CHECK((d.changedNodes().size() == 1));

  // a second node appends
  d.markDirty(nb, DirtyField);
  CHECK((d.changedNodes().size() == 2));

  d.clear();
  CHECK((d.flags(na) == DirtyNone && d.changedNodes().empty()));
}

TEST_CASE("dirty tracker: only this tick's first writes determine order and flags") {
  DirtyTracker d;
  int keys[24]{};
  const auto node = [&](int i) { return reinterpret_cast<const X3DNode *>(&keys[i]); };
  for (int i = 0; i < 24; ++i) d.markDirty(node(i), DirtyChildren);
  d.clear();

  d.markDirty(node(0), DirtyField);
  d.markDirty(node(0), DirtyBounds);
  d.markDirty(node(1), DirtyLocalTransform);
  CHECK(d.flags(node(0)) == (DirtyField | DirtyBounds));
  CHECK(d.flags(node(1)) == DirtyLocalTransform);
  CHECK(d.flags(node(2)) == DirtyNone);
  d.markDirty(node(17), DirtyField);
  d.markDirty(node(2), DirtyHint);
  CHECK(d.changedNodes() == std::vector<const X3DNode *>{node(0), node(1), node(17), node(2)});
  CHECK(d.flags(node(3)) == DirtyNone);
  CHECK(d.flags(node(17)) == DirtyField);

  d.removeNodes({node(1), node(17)});
  d.markDirty(node(1), DirtyBounds);
  CHECK(d.changedNodes() == std::vector<const X3DNode *>{node(0), node(2), node(1)});
  CHECK(d.flags(node(1)) == DirtyBounds);
  CHECK(d.flags(node(2)) == DirtyHint);
  CHECK(d.flags(node(17)) == DirtyNone);
}
