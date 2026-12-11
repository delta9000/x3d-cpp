// binding_system_test.cpp — enrol bindable nodes, default-bind, then fire set_bind
// through the wired handler (which posts isBound via the supplied poster/clock).
// BindingSystem is decoupled from X3DExecutionContext via callbacks; here the
// callbacks drive a real context so the posted isBound events get delivered.
#include "BindingSystem.hpp"
#include "X3DExecutionContext.hpp"
#include "x3d/nodes/Group.hpp"
#include "x3d/nodes/X3DBindableNode.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include "X3DScene.hpp"
#include "X3DDocument.hpp" // out-of-line Scene::addRootNode
#include <any>
#include "doctest/doctest.h"
#include <memory>
#include <string>
using namespace x3d::runtime;
using namespace x3d::nodes;

static X3DBindableNode* bindable(const std::shared_ptr<X3DNode>& n) {
  return dynamic_cast<X3DBindableNode*>(n.get());
}

TEST_CASE("binding system: defaults bind per category and set_bind switches Viewpoints") {
  auto vp1 = createX3DNode("Viewpoint");
  auto vp2 = createX3DNode("Viewpoint");
  auto nav = createX3DNode("NavigationInfo");
  Scene scene;
  scene.addRootNode(vp1); scene.addRootNode(vp2); scene.addRootNode(nav);

  X3DExecutionContext ctx;
  BindingSystem bs;
  bs.enrollScene(scene,
      [&](X3DNode* n, const std::string& f, std::any v){ ctx.postEvent(n, f, std::move(v)); },
      [&]{ return ctx.now(); });
  bs.bindDefaults();

  // Defaults: first of each category bound.
  CHECK((bs.bound("Viewpoint") == vp1.get()));
  CHECK((bs.bound("NavigationInfo") == nav.get()));
  CHECK((bindable(vp1)->getIsBound() == true));
  CHECK((bindable(vp2)->getIsBound() == false));

  // Fire set_bind TRUE on vp2 via its onSet_bind (as the cascade would), then drain
  // so the posted isBound events are delivered to the emit thunks.
  bindable(vp2)->onSet_bind(true);
  ctx.process();
  CHECK((bs.bound("Viewpoint") == vp2.get()));
  CHECK((bindable(vp2)->getIsBound() == true));
  CHECK((bindable(vp1)->getIsBound() == false));
  // NavigationInfo category untouched by a Viewpoint bind.
  CHECK((bs.bound("NavigationInfo") == nav.get()));

  // set_bind FALSE on vp2 -> back to vp1.
  bindable(vp2)->onSet_bind(false);
  ctx.process();
  CHECK((bs.bound("Viewpoint") == vp1.get()));
  CHECK((bindable(vp1)->getIsBound() == true));
}

TEST_CASE("binding system visits shared nodes once per enrollment") {
  struct CountedGroup : Group {
    mutable unsigned visits = 0;

    const x3d::core::FieldTable &fields() const override {
      ++visits;
      return Group::fields();
    }
  };

  const auto first = createX3DNode("Viewpoint");
  const auto second = createX3DNode("Viewpoint");
  const auto shared = std::make_shared<CountedGroup>();
  shared->setChildren({first});
  std::shared_ptr<X3DNode> root = shared;
  for (int i = 0; i < 8; ++i) {
    auto group = std::make_shared<Group>();
    group->setChildren({root, root});
    root = std::move(group);
  }

  Scene scene;
  scene.addRootNode(root);
  scene.addRootNode(second);
  scene.protoPeerNodes.push_back(shared);
  shared->visits = 0;

  BindingSystem bindings;
  bindings.enrollScene(scene, [](X3DNode *, const std::string &, const std::any &) {},
                      [] { return 0.0; });
  CHECK(shared->visits == 1);
  bindings.bindDefaults();
  CHECK(bindings.bound("Viewpoint") == first.get());

  shared->visits = 0;
  bindings.enrollAdditional(root.get());
  CHECK(shared->visits == 1);
}
