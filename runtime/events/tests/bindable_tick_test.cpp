// bindable_tick_test.cpp — end-to-end: buildSceneGraph default-binds the first Viewpoint;
// a set_bind event delivered through tick switches the bound node and fires isBound.
#include "X3DExecutionContext.hpp"
#include "x3d/nodes/X3DBindableNode.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include "X3DScene.hpp"
#include "X3DDocument.hpp"
#include <algorithm>
#include <any>
#include "doctest/doctest.h"
#include <iterator>
#include <memory>
#include <string>
#include <vector>
using namespace x3d::runtime;
using namespace x3d::core;
using namespace x3d::nodes;
static X3DBindableNode* bnd(const std::shared_ptr<X3DNode>& n) {
  return dynamic_cast<X3DBindableNode*>(n.get());
}

TEST_CASE("bindable tick: set_bind through tick switches and restores the bound Viewpoint") {
  auto vp1 = createX3DNode("Viewpoint");
  auto vp2 = createX3DNode("Viewpoint");
  Scene scene; scene.addRootNode(vp1); scene.addRootNode(vp2);

  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  CHECK((ctx.boundViewpoint() == vp1.get()));
  CHECK((bnd(vp1)->getIsBound() == true));

  ctx.postEvent(vp2.get(), "set_bind", std::any(SFBool(true)));
  ctx.tick(1.0);
  CHECK((ctx.boundViewpoint() == vp2.get()));
  CHECK((bnd(vp2)->getIsBound() == true));
  CHECK((bnd(vp1)->getIsBound() == false));

  ctx.postEvent(vp2.get(), "set_bind", std::any(SFBool(false)));
  ctx.tick(2.0);
  CHECK((ctx.boundViewpoint() == vp1.get()));
  CHECK((bnd(vp1)->getIsBound() == true));
}

// §7.2.2: the first encountered node sends an isBound TRUE event, not only a value.
TEST_CASE("bindable tick: the read's binds send events in a timestamp before the first tick") {
  auto fog = createX3DNode("Fog");
  auto fog2 = createX3DNode("Fog");
  Scene scene;
  scene.addRootNode(fog);
  scene.addRootNode(fog2);

  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  std::vector<std::string> sent;
  ctx.addDeliveryTap([&](const FieldAddress &to, const std::any &value, bool) {
    if (to.node != fog.get() && to.node != fog2.get()) return;
    std::string event = (to.node == fog.get() ? "fog." : "fog2.") + to.field;
    if (const auto *b = std::any_cast<SFBool>(&value)) event += *b ? " TRUE" : " FALSE";
    sent.push_back(event + (ctx.now() < 1.0 ? " early" : ""));
  });
  // Queued before the first tick, this input still belongs to that tick.
  ctx.postEvent(fog2.get(), "set_bind", std::any(SFBool(true)));
  ctx.tick(1.0);
  const auto at = [&](const std::string &event) {
    return std::find(sent.begin(), sent.end(), event) - sent.begin();
  };
  CHECK(at("fog.isBound TRUE early") == 0);
  CHECK(at("fog.isBound TRUE early") < at("fog.isBound FALSE"));
  CHECK(at("fog.isBound FALSE") < std::ssize(sent));
  CHECK(at("fog2.isBound TRUE") < std::ssize(sent));
  sent.clear();
  ctx.tick(2.0);
  CHECK(sent.empty());
}
