#include "CameraFit.hpp"
#include "RuntimeSession.hpp"
#include "SessionView.hpp"
#include "X3DParse.hpp"
#include "doctest/doctest.h"

#include <memory>
#include <string>

using namespace x3d::runtime;
using namespace x3d::core;
using Problem = PointerAim::Problem;

namespace {

std::unique_ptr<RuntimeSession> viewSession(const std::string &body) {
  SessionOptions options;
  options.interaction.pointingSensors = true;
  options.interaction.anchors = true;
  auto session = RuntimeSession::create(
      x3d::codec::parseDocument("<X3D profile='Immersive' version='4.0'><Scene>" + body +
                                "</Scene></X3D>"),
      std::move(options));
  session->tick(0);
  return session;
}

const X3DNode *named(RuntimeSession &session, const char *def) {
  return session.scene().resolve(def).get();
}

PointerAim aim(RuntimeSession &session, const char *def, const ViewRequest &request = {}) {
  return aimAtNode(session, sessionView(session, request), named(session, def), 400, 300);
}

SFVec3f eyeOf(const SessionView &view) {
  return view.camera.viewMatrix.inverse().transformPoint({0, 0, 0});
}

constexpr const char *kBox = "<Shape><Box size='1 1 1'/></Shape>";

} // namespace

TEST_SUITE_BEGIN("session_view");

TEST_CASE("A view is the bound Viewpoint, a named one, an eye or a framed node") {
  auto session = viewSession(
      "<Viewpoint DEF='Front' description='The front' position='0 0 8'/>"
      "<Transform translation='100 0 0'><Viewpoint DEF='Far' position='0 5 0'/>"
      "<Group DEF='Thing'>" + std::string(kBox) + "</Group></Transform><Group DEF='Empty'/>");
  auto &ctx = session->context();
  CHECK(eyeOf(sessionView(*session)).z == doctest::Approx(8));
  CHECK(sessionView(*session).viewpoint == named(*session, "Front"));

  const auto far = sessionView(*session, {.viewpoint = findViewpoint(*session, "Far")});
  CHECK(eyeOf(far).x == doctest::Approx(100));
  CHECK(eyeOf(far).y == doctest::Approx(5));
  CHECK(ctx.boundViewpoint() == named(*session, "Front"));
  CHECK(findViewpoint(*session, "The front") == named(*session, "Front"));
  CHECK(findViewpoint(*session, "2") == named(*session, "Far"));
  CHECK_THROWS_WITH(findViewpoint(*session, "Back"),
                    "no Viewpoint 'Back'; the scene has 1 Front 'The front', 2 Far");

  const auto from = sessionView(*session, {.eye = ViewRequest::Eye{{0, 10, 0}, {0, 0, 0}}});
  CHECK(from.camera.viewMatrix.transformPoint({0, 0, 0}).z == doctest::Approx(-10));

  const auto framed = sessionView(*session, {.frame = named(*session, "Thing")});
  const auto middle = framed.camera.viewMatrix.transformPoint({100, 0, 0});
  CHECK(std::abs(middle.x) < 1e-3f);
  CHECK(middle.z < -1);
  CHECK(framed.viewpoint == nullptr);
  CHECK_THROWS(sessionView(*session, {.frame = named(*session, "Empty")}));
  CHECK_THROWS(sessionView(*session, {.eye = ViewRequest::Eye{{1, 1, 1}, {1, 1, 1}}}));
  CHECK_THROWS(sessionView(*session, {.viewpoint = named(*session, "Thing")}));
}

TEST_CASE("Without a Viewpoint the view is the viewer's, and the whole scene can be framed") {
  auto session = viewSession("<Transform translation='50 0 0'>" + std::string(kBox) + "</Transform>");
  CHECK(eyeOf(sessionView(*session)).z == doctest::Approx(10));
  const auto whole = sessionView(*session, {.whole = true});
  CHECK(std::abs(whole.camera.viewMatrix.transformPoint({50, 0, 0}).x) < 1e-3f);
  CHECK(session->context().setViewerWorldPose(Mat4::translation(SFVec3f{1, 2, 3})));
  CHECK(eyeOf(sessionView(*session)).y == doctest::Approx(2));

  auto empty = viewSession("<Group/>");
  CHECK_THROWS_WITH(sessionView(*empty, {.whole = true}), "nothing to frame: the scene shows no geometry");
}

TEST_CASE("A host's own projection aims too") {
  auto session = viewSession("<Viewpoint position='0 0 10'/><Transform translation='9 0 0'><TouchSensor DEF='T'/>" +
                             std::string(kBox) + "</Transform>");
  CHECK(aim(*session, "T").problem == Problem::OutOfView);
  auto wide = sessionView(*session).camera;
  const auto world = wide.viewMatrix;
  wide.fieldOfView = 2;
  REQUIRE(session->context().setViewVolumes(std::array{extract::projection(wide, 4.0f / 3) * world}, {},
                                            ClipDepth::MinusOneToOne));
  session->tick(0.1);
  CHECK(aim(*session, "T").problem == Problem::None);
}

TEST_CASE("Pressing a named sensor touches it") {
  auto session = viewSession(
      "<Viewpoint position='0 0 10'/>"
      "<Transform translation='-2 0 0'><TouchSensor DEF='Left'/>"
      "<Shape DEF='Button'><Box size='1 1 1'/></Shape></Transform>"
      "<Transform translation='2 0 0'><TouchSensor DEF='Right'/><Shape USE='Button'/></Transform>");
  const auto right = aim(*session, "Right");
  REQUIRE(right.problem == Problem::None);
  REQUIRE(right.targets.sensors.size() == 1);
  CHECK(right.targets.sensors.front() == named(*session, "Right"));
  CHECK(right.bearing.x > 0.5f);
  CHECK(right.bearing.y == doctest::Approx(0.5f).epsilon(0.01));
  CHECK(aim(*session, "Left").bearing.x < 0.5f);

  // The same position, asked for by picture coordinates.
  const auto view = sessionView(*session);
  const auto at = aimAtPoint(*session, view, right.bearing.x, right.bearing.y, 400, 300);
  CHECK(at.targets.sensors == right.targets.sensors);

  auto &ctx = session->context();
  int touches = 0;
  ctx.addDeliveryTap([&](const FieldAddress &addr, const std::any &, bool) {
    touches += addr.node == named(*session, "Right") && addr.field == "touchTime";
  });
  setPointer(ctx, right.bearing);
  ctx.setPointerButton(true);
  ctx.setPointerButton(false);
  session->tick(1);
  session->tick(2);
  CHECK(touches == 1);
}

TEST_CASE("Aiming finds geometry with a hole in its middle and geometry partly covered") {
  auto session = viewSession(
      "<Viewpoint position='0 0 10'/>"
      "<Group><TouchSensor DEF='Ring'/>"
      "<Transform translation='-2 0 0'>" + std::string(kBox) + "</Transform>"
      "<Transform translation='2 0 0'>" + std::string(kBox) + "</Transform></Group>"
      "<Group><TouchSensor DEF='Peeking'/><Transform translation='0 0 -2'><Shape><Box size='1 3 1'/>"
      "</Shape></Transform></Group>"
      "<Transform DEF='Front'><Shape><Box size='1.5 1 1'/></Shape></Transform>");
  CHECK(aim(*session, "Ring").problem == Problem::None);
  const auto peeking = aim(*session, "Peeking");
  REQUIRE(peeking.problem == Problem::None);
  CHECK(peeking.targets.sensors.front() == named(*session, "Peeking"));
}

TEST_CASE("Aiming says why a press cannot reach a node") {
  auto session = viewSession(
      "<Viewpoint DEF='V' position='0 0 10'/><Viewpoint DEF='Behind' position='0 0 -10' orientation='0 1 0 3.1416'/>"
      "<Transform translation='0 -3 0'><TouchSensor DEF='Off' enabled='false'/>" + std::string(kBox) + "</Transform>"
      "<Group><TouchSensor DEF='Alone'/></Group>"
      "<Transform translation='500 0 0'><TouchSensor DEF='Aside'/>" + std::string(kBox) + "</Transform>"
      "<Transform translation='0 0 -3'><TouchSensor DEF='Hidden'/>" + std::string(kBox) + "</Transform>"
      "<Transform DEF='Wall' translation='0 0 -1'><Shape DEF='Panel'><Box size='4 4 .1'/></Shape></Transform>"
      "<Transform translation='0 2.5 0'><TouchSensor DEF='Outer'/><Group><TouchSensor DEF='Inner'/>" +
      std::string(kBox) + "</Group></Transform>"
      "<Switch whichChoice='-1'><Group><TouchSensor DEF='Switched'/>" + std::string(kBox) + "</Group></Switch>");
  const auto name = [](const X3DNode *n) { return n ? n->getDEF() : std::string(); };
  CHECK(aim(*session, "Off").problem == Problem::Disabled);
  CHECK(aim(*session, "Alone").problem == Problem::NotShown);
  CHECK(aim(*session, "Switched").problem == Problem::NotShown);
  CHECK(aim(*session, "Aside").problem == Problem::OutOfView);
  const auto hidden = aim(*session, "Hidden");
  CHECK(hidden.problem == Problem::Covered);
  CHECK(name(hidden.blocker) == "Panel");
  CHECK(describeProblem(hidden, "Hidden", name) == "Hidden is covered by Panel in this view");
  CHECK(aim(*session, "Hidden", {.viewpoint = named(*session, "Behind")}).problem == Problem::None);
  const auto outer = aim(*session, "Outer");
  CHECK(outer.problem == Problem::OtherSensor);
  CHECK(name(outer.blocker) == "Inner");
  CHECK(aim(*session, "Inner").problem == Problem::None);
}

TEST_CASE("Aiming reaches Anchors, plain geometry, PROTO bodies and layers") {
  auto session = viewSession(
      "<ProtoDeclare name='Button'><ProtoBody><Group><TouchSensor DEF='Inside'/>"
      "<Shape><Sphere radius='.5'/></Shape></Group></ProtoBody></ProtoDeclare>"
      "<LayerSet activeLayer='1' order='1 2'><Layer><Viewpoint position='0 0 10'/>"
      "<Anchor DEF='Link' url='\"x.x3d\"'>" + std::string(kBox) + "</Anchor>"
      "<Transform DEF='Plain' translation='2 0 0'><Shape><Box DEF='Cube' size='1 1 1'/></Shape></Transform>"
      "<Transform translation='-2 0 0'><ProtoInstance DEF='P' name='Button'/></Transform></Layer>"
      "<Layer><Viewport clipBoundary='0 .5 0 .5' containerField='viewport'/><Viewpoint position='0 0 5'/>"
      "<TouchSensor DEF='Overlay'/>" + std::string(kBox) + "</Layer></LayerSet>");
  CHECK(aim(*session, "Link").targets.anchor == named(*session, "Link"));
  CHECK(aim(*session, "Plain").problem == Problem::None);
  CHECK(aim(*session, "Cube").problem == Problem::None);
  const auto overlay = aim(*session, "Overlay");
  REQUIRE(overlay.problem == Problem::None);
  CHECK(overlay.bearing.x == doctest::Approx(0.25f).epsilon(0.02));
  CHECK(overlay.bearing.y == doctest::Approx(0.75f).epsilon(0.02));
  CHECK_THROWS(sessionView(*session, {.frame = named(*session, "Overlay")})); // not the layer that navigates
  const auto view = sessionView(*session);
  const auto button = aimAtPoint(*session, view, 0.2f, 0.5f, 400, 300);
  CHECK(button.bearing.present);
  CHECK_FALSE(aimAtPoint(*session, view, 1.5f, 0.5f, 400, 300).bearing.present);
}

TEST_CASE("A refusal names what is really in the way") {
  auto session = viewSession(
      "<LayerSet activeLayer='1' order='1 2'><Layer><Viewpoint position='0 0 10'/><Group DEF='World'>"
      "<Transform translation='0 0 -5'><Group><TouchSensor DEF='T'/><Shape><Box size='.1 .1 .1'/></Shape></Group></Transform>" +
      std::string(kBox) + "</Group></Layer>"
      "<Layer pickable='false'><Viewpoint position='0 0 10'/><Group><TouchSensor DEF='Glass'/>"
      "<Transform translation='2 0 0'>" + std::string(kBox) + "</Transform></Group></Layer></LayerSet>");
  const auto covered = aim(*session, "T");
  CHECK(covered.problem == Problem::Covered);
  REQUIRE(covered.blocker);
  CHECK(covered.blocker != named(*session, "World"));
  CHECK(aim(*session, "Glass").problem == Problem::NotPickable);
}

TEST_CASE("A host's volume in an offset viewport aims where the pointer meets the sensor") {
  auto session = viewSession(
      "<LayerSet activeLayer='1' order='1'><Layer><Viewport containerField='viewport' clipBoundary='.5 1 0 1'/>"
      "<Viewpoint position='0 0 10'/><Group><TouchSensor DEF='T'/>" + std::string(kBox) + "</Group></Layer></LayerSet>");
  auto camera = sessionView(*session).camera;
  REQUIRE(session->context().setViewVolumes(std::array{extract::projection(camera, 4.0f / 3) * camera.viewMatrix},
                                            {}, ClipDepth::MinusOneToOne, std::array{ViewPixels{400, 300}}));
  session->tick(0.1);
  const auto pressed = aimAtNode(*session, sessionView(*session), named(*session, "T"), 400, 300);
  CHECK(pressed.problem == Problem::None);
}

TEST_CASE("A sensor over very many shapes is found, or not called covered") {
  std::string row;
  for (int i = 0; i < 1100; ++i)
    row += "<Transform translation='" + std::to_string(-4 + i * 8.0 / 1100) + " 0 0'><Shape><Box size='.005 .5 .1'/></Shape></Transform>";
  const std::string head = "<Viewpoint position='0 0 10'/><Group><TouchSensor DEF='T'/>" + row + "</Group>";
  auto part = viewSession(head + "<Transform translation='-3 0 2'><Shape><Box size='6 4 .1'/></Shape></Transform>");
  CHECK(aim(*part, "T").problem == Problem::None);
  auto all = viewSession(head + "<Transform translation='0 0 2'><Shape DEF='Wall'><Box size='20 4 .1'/></Shape></Transform>");
  CHECK(aim(*all, "T").problem == Problem::Missed);
}

TEST_SUITE_END();
