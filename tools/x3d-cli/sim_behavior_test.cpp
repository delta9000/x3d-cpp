// Check interpolated values, sensor crossings, and trace determinism.
// Pass the fixtures directory as X3D_TEST_DATA_DIR.
#include "doctest/doctest.h"
#include "x3d/document.hpp"
#include "RuntimeSession.hpp"

#include "sim_runtime.hpp"
#include "sim_tracer.hpp"

#include "x3d/nodes/Group.hpp"
#include "x3d/nodes/Transform.hpp"

#include <cmath>
#include <iostream>
#include <string>
#include <vector>

using namespace x3d::core;

namespace {
// Build + wire a scene's full runtime; returns the live context (the doc must
// outlive it, so the caller owns both).
void wire(x3d::sdk::X3DDocument &doc, x3d::runtime::X3DExecutionContext &ctx) {
  ctx.buildSceneGraph(doc.scene);
  ctx.buildFrom(doc.scene);
  x3d::sim::attachFullRuntime(doc.scene, ctx);
}

void testInterpolatorMidCycle(const std::string &dir) {
  auto doc = x3d::sdk::parseFile(dir + "/sim-anim.x3d");
  x3d::runtime::X3DExecutionContext ctx;
  wire(doc, ctx);

  // Drive to t=0.5 at fps=4 (ticks at 0, .25, .5).
  const double dt = 0.25;
  for (int k = 0; k <= 2; ++k) ctx.tick(k * dt);  // last tick t=0.5

  auto mover = doc.scene.resolve("Mover");
  REQUIRE((mover && "Mover DEF must resolve"));
  auto *xf = dynamic_cast<x3d::nodes::Transform *>(mover.get());
  REQUIRE((xf && "Mover must be a Transform"));
  const SFVec3f tr = xf->getTranslation();
  std::cout << "  [interp] Mover.translation at t=0.5 = (" << tr.x << ", "
            << tr.y << ", " << tr.z << ")\n";
  // keyValue 0..10 over fraction 0..1; at t=0.5 in a 1s cycle, fraction=0.5.
  REQUIRE((std::fabs(tr.x - 5.0f) < 1e-3f &&
         "translation.x must be ~5 at t=0.5 (lerp 0..10 @ 0.5)"));
  REQUIRE((std::fabs(tr.y) < 1e-4f && std::fabs(tr.z) < 1e-4f));
}

void testProximityCrossing(const std::string &dir) {
  auto doc = x3d::sdk::parseFile(dir + "/sim-proximity.x3d");
  x3d::runtime::X3DExecutionContext ctx;
  wire(doc, ctx);

  auto region = doc.scene.resolve("Region");
  REQUIRE((region && "Region DEF must resolve"));

  // Record (tick -> isActive) via the tracer watching Region.isActive.
  x3d::sim::FieldTracer tracer(doc.scene, {"Region.enterTime", "Region.exitTime"});
  const double fps = 10.0, dur = 1.0;
  const SFVec3f from{-5, 0, 0}, to{5, 0, 0};

  int enterTick = -1, exitTick = -1;
  auto applyMove = [&](double t) {
    double f = std::min(1.0, std::max(0.0, t / dur));
    SFVec3f p{from.x + (to.x - from.x) * (float)f, 0, 0};
    ctx.setHeadPose(p, SFRotation{0, 0, 1, 0});
  };
  applyMove(0.0);
  tracer.baseline();
  // Use the same t-formula as cmdSim: k * (1.0/fps) — not k/fps — so this
  // test exercises the exact double values the CLI produces (they differ by 1
  // ULP for some k).
  const double dt_prox = 1.0 / fps;
  for (int k = 0; k < 10; ++k) {
    double t = static_cast<double>(k) * dt_prox;
    applyMove(t);
    ctx.tick(t);
    auto tr = tracer.diff(k, t);
    for (auto &c : tr.changes) {
      if (c.field == "enterTime") enterTick = k;
      if (c.field == "exitTime") exitTick = k;
    }
  }
  std::cout << "  [proximity] enterTick=" << enterTick
            << " exitTick=" << exitTick << "\n";
  // Box size 2 (|x|<=1). Viewer x = -5 + 10*t. Enters at x=-1 -> t=0.4 (tick 4),
  // exits at x=+1 -> t=0.7 (tick 7).
  REQUIRE((enterTick == 4 && "ProximitySensor enterTime must fire at tick 4 (x=-1)"));
  REQUIRE((exitTick == 7 && "ProximitySensor exitTime must fire at tick 7 (x=+1)"));
}

std::string runTrace(const std::string &path) {
  auto doc = x3d::sdk::parseFile(path);
  x3d::runtime::X3DExecutionContext ctx;
  wire(doc, ctx);
  x3d::sim::FieldTracer tracer(doc.scene, {});
  tracer.baseline();
  std::string out;
  for (int k = 0; k < 30; ++k) {
    double t = k / 30.0;
    ctx.tick(t);
    auto tr = tracer.diff(k, t);
    for (auto &c : tr.changes)
      out += std::to_string(tr.tick) + ":" + c.node + "." + c.field + "=" +
             c.value + "\n";
  }
  return out;
}

void testDeterminism(const std::string &dir) {
  std::string a = runTrace(dir + "/sim-anim.x3d");
  std::string b = runTrace(dir + "/sim-anim.x3d");
  std::cout << "  [determinism] trace bytes=" << a.size() << "\n";
  REQUIRE((!a.empty() && "trace must be non-empty"));
  REQUIRE((a == b && "two runs must yield byte-identical traces"));
}

}  // namespace

TEST_CASE("interpolator mid-cycle") { testInterpolatorMidCycle(X3D_TEST_DATA_DIR); }

TEST_CASE("proximity crossing") { testProximityCrossing(X3D_TEST_DATA_DIR); }

TEST_CASE("determinism") { testDeterminism(X3D_TEST_DATA_DIR); }

// buildNodeIndex walks with an explicit stack: a scene graph far deeper than
// the native stack allows still indexes in document order.
TEST_CASE("field tracer indexes a very deep scene graph") {
  constexpr int kDepth = 200000;
  std::vector<std::shared_ptr<x3d::nodes::Group>> chain;
  chain.reserve(kDepth);
  for (int i = 0; i < kDepth; ++i) chain.push_back(std::make_shared<x3d::nodes::Group>());
  for (int i = 0; i + 1 < kDepth; ++i) chain[i]->setChildren({chain[i + 1]});
  x3d::runtime::Scene scene;
  scene.rootNodes.push_back(chain.front());
  {
    x3d::sim::FieldTracer tracer(scene, {});
    CHECK(tracer.nodeNamed("Group#0") == chain.front().get());
    CHECK(tracer.nodeNamed("Group#" + std::to_string(kDepth - 1)) == chain.back().get());
  }
  // Unlink top-down so destruction does not recurse through the chain.
  scene.rootNodes.clear();
  for (auto &g : chain) g->setChildren({});
}

TEST_CASE("trace names lead to the parts of PROTO instances and Inlines") {
  const auto doc = x3d::sdk::parseDocument(R"(<X3D profile='Full' version='4.0'><Scene>
    <ProtoDeclare name='Socket'><ProtoBody><Transform><Shape><Sphere DEF='Pin'/></Shape></Transform></ProtoBody></ProtoDeclare>
    <ProtoDeclare name='Lamp'><ProtoBody>
      <Transform><Shape><Appearance><Material DEF='Glow'/></Appearance><Box/></Shape><Shape/><ProtoInstance name='Socket' DEF='Low'/></Transform>
      <TimeSensor DEF='Clock'/><ScalarInterpolator/></ProtoBody></ProtoDeclare>
    <Shape><Box/></Shape>
    <ProtoInstance name='Lamp' DEF='Left'/><ProtoInstance name='Lamp'/><ProtoInstance name='Lamp'/>
    <Shape><Box/></Shape></Scene></X3D>)", x3d::sdk::Encoding::XML);
  x3d::sim::FieldTracer tracer(doc.scene, {});
  for (const char *name : {"Left", "Left/Shape#0", "Left/Glow", "Left/Box#0", "Left/Shape#1", "Left/Low", "Left/Low/Pin",
                           "Left/Clock", "Left/ScalarInterpolator#0", "Lamp#0/Glow", "Lamp#1", "Lamp#1/Clock",
                           "Shape#0", "Shape#1", "Box#1"}) {
    CAPTURE(name);
    const auto *node = tracer.nodeNamed(name);
    REQUIRE(node);
    CHECK(tracer.nameOf(node) == name);
  }
  CHECK(tracer.nodeNamed("Shape#1") == doc.scene.rootNodes.back().get());
  CHECK_FALSE(tracer.nodeNamed("Shape#2"));

  auto inlined = x3d::sdk::parseDocument(
      "<X3D profile='Full' version='4.0'><Scene><Inline DEF='Room' url='\"trace-names-room.x3d\"'/><Group DEF='Lid'/></Scene></X3D>", x3d::sdk::Encoding::XML);
  x3d::runtime::SessionOptions options;
  options.inlineResolver = [](const x3d::core::MFString &, const std::string &) {
    return std::make_shared<x3d::runtime::Scene>(std::move(x3d::sdk::parseDocument(
        "<X3D profile='Full' version='4.0'><Scene><Group DEF='Lid'><Group/></Group></Scene></X3D>", x3d::sdk::Encoding::XML).scene));
  };
  const auto session = x3d::runtime::RuntimeSession::create(inlined, options);
  session->tick(0);
  const x3d::sim::FieldTracer inside(session->scene(), {});
  REQUIRE(inside.nodeNamed("Room::Lid"));
  CHECK(inside.nodeNamed("Room::Lid") != inside.nodeNamed("Lid"));
  CHECK(inside.nodeNamed("Room::Group#0"));
}

TEST_CASE("a long PROTO name or DEF is not repeated in every trace name") {
  const std::string text(5000, 'n');
  std::string body;
  for (int i = 0; i < 100; ++i) body += "<Group/>";
  for (const bool def : {false, true}) {
    const std::string proto = def ? "P" : text;
    const auto doc = x3d::sdk::parseDocument("<X3D profile='Full' version='4.0'><Scene><ProtoDeclare name='" + proto +
        "'><ProtoBody><Transform>" + body + "</Transform></ProtoBody></ProtoDeclare><ProtoInstance name='" + proto + "'" +
        (def ? " DEF='" + text + "'" : "") + "/></Scene></X3D>", x3d::sdk::Encoding::XML);
    const x3d::sim::FieldTracer tracer(doc.scene, {});
    const auto *instance = doc.scene.rootNodes.front().get();
    CHECK(tracer.nameOf(instance) == (def ? text : "Transform#0"));
    CHECK(tracer.nodeNamed(def ? "Group#99" : "Transform#0/Group#99"));
  }
}

TEST_CASE("a watched name can hold dots before and after the node") {
  const auto doc = x3d::sdk::parseDocument(
      "<X3D profile='Full' version='4.0'><Scene><Group DEF='A'/><Group DEF='A.b'/></Scene></X3D>", x3d::sdk::Encoding::XML);
  const x3d::sim::FieldTracer tracer(doc.scene, {});
  using Split = std::pair<const x3d::nodes::X3DNode *, std::string>;
  const auto *a = tracer.nodeNamed("A"), *ab = tracer.nodeNamed("A.b");
  CHECK(tracer.splitSpec("A.visible") == Split{a, "visible"});
  CHECK(tracer.splitSpec("A.b.visible") == Split{ab, "visible"});
  CHECK(tracer.splitSpec("A.loadURL.parameter") == Split{a, "loadURL.parameter"});
  CHECK_FALSE(tracer.splitSpec("B.visible").first);
  CHECK_FALSE(tracer.splitSpec("visible").first);
}
