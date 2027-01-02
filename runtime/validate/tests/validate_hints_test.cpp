#include "validate_test_detail.hpp"
#include "doctest/doctest.h"

#include <string>
#include <vector>

using namespace validate_test_detail;

TEST_SUITE_BEGIN("validate_hints");

namespace {

const std::string kBall = "<Shape><Appearance><Material/></Appearance><Sphere/></Shape>";

std::vector<std::string> hints(const std::string &scene) {
  const auto doc = parse(("<X3D version='4.0' profile='Full'><Scene>" + scene + "</Scene></X3D>").c_str());
  const auto session = sdk::RuntimeSession::create(doc);
  session->tick(0);
  std::vector<std::string> out;
  for (const auto &hint : sdk::sceneHints(*session)) {
    CHECK(hint.category == Category::Hint);
    CHECK(hint.severity == Severity::Hint);
    CHECK(hint.line == lineInText(hint.message));
    out.push_back(bare(hint.message));
  }
  return out;
}

/// The one hint of `scene`, or what it had instead.
std::string hint(const std::string &scene) {
  const auto all = hints(scene);
  if (all.size() == 1) return all.front();
  std::string out = std::to_string(all.size()) + " hints";
  for (const auto &one : all) out += "\n" + one;
  return out;
}

std::string route(const std::string &from, const std::string &to) {
  const auto end = [](const std::string &text, const std::string &side) {
    const auto dot = text.find('.');
    return " " + side + "Node='" + text.substr(0, dot) + "' " + side + "Field='" + text.substr(dot + 1) + "'";
  };
  return "<ROUTE" + end(from, "from") + end(to, "to") + "/>";
}

} // namespace

TEST_CASE("a scene that works has no hints") {
  CHECK(hints(kBall).empty());
  CHECK(hints("<Viewpoint position='0 0 6'/><Transform DEF='T'>" + kBall + "<TouchSensor DEF='Touch'/></Transform>"
              "<TimeSensor DEF='Clock' cycleInterval='2'/>"
              "<OrientationInterpolator DEF='Turn' key='0 0.25 0.5 0.75 1' "
              "keyValue='0 1 0 0 0 1 0 1.5708 0 1 0 3.1416 0 1 0 4.7124 0 1 0 6.2832'/>" +
              route("Touch.touchTime", "Clock.startTime") + route("Clock.fraction_changed", "Turn.set_fraction") +
              route("Turn.value_changed", "T.rotation"))
            .empty());
}

TEST_CASE("hints about the first view") {
  CHECK(hint("<Group/>") == "the scene draws nothing: it has no Shape with geometry");
  CHECK(hint("<Switch>" + kBall + "</Switch>").starts_with("the scene draws nothing: every Shape is hidden"));
  CHECK(hints("<LOD range='30'><Group/>" + kBall + "</LOD>").empty());
  CHECK(hints("<Switch DEF='S'>" + kBall + "</Switch><Group>" "<TimeSensor DEF='Clock' loop='true'/>"
              "<IntegerSequencer DEF='Next' key='0' keyValue='0'/></Group>" +
              route("Clock.fraction_changed", "Next.set_fraction") + route("Next.value_changed", "S.whichChoice"))
            .empty());
  CHECK(hint("<Background/>").starts_with("0 hints"));
  CHECK(hint("<Viewpoint position='0 0 -10'/>" + kBall) ==
        "the scene opens on an empty view, with every shape behind it: the first Viewpoint is at 0 0 -10 "
        "looking along 0 0 -1, and the shapes fill -1 -1 -1 to 1 1 1");
  CHECK(hint("<Transform translation='500 0 0'>" + kBall + "</Transform>")
            .starts_with("the scene opens on an empty view: the default view is at 0 0 10"));
  CHECK(hint("<Viewpoint position='0 0 9000'/>" + kBall).starts_with("the scene opens with its shapes too small to see"));
  // Something may bring the shape or the camera round.
  CHECK(hints("<Viewpoint DEF='V' position='0 0 -10'/>" + kBall +
              "<TimeSensor DEF='Clock' loop='true'/><PositionInterpolator DEF='Path' key='0 1' keyValue='0 0 10 0 0 9'/>" +
              route("Clock.fraction_changed", "Path.set_fraction") + route("Path.value_changed", "V.position"))
            .empty());
  // A turn swings a shape round the centre of the turn.
  const auto swung = [](const std::string &transform, const std::string &z) {
    return "<Transform DEF='T' " + transform + "><Shape><IndexedFaceSet solid='false' coordIndex='0 1 2 -1'><Coordinate point='0 0 " +
           z + " 1 0 " + z + " 0 1 " + z + "'/></IndexedFaceSet></Shape></Transform><TimeSensor DEF='Clock' loop='true'/>"
           "<OrientationInterpolator DEF='Turn' key='0 0.5 1' keyValue='0 1 0 0 0 1 0 3 0 1 0 6'/>" +
           route("Clock.fraction_changed", "Turn.set_fraction") + route("Turn.value_changed", "T.rotation");
  };
  CHECK(hints(swung("", "20")).empty());
  CHECK(hints("<Transform scale='1 1 20'>" + swung("", "1") + "</Transform>").empty());
  CHECK(hints(swung("translation='0 0 21' center='0 0 -20'", "0")).empty());
  CHECK(hint(swung("translation='0 0 40'", "20")).starts_with("the scene opens on an empty view, with every shape behind it"));
  CHECK(hint(swung("center='0 0 20'", "20")).starts_with("the scene opens on an empty view"));
  // In a layout the units are not metres.
  const std::string clock = "<TimeSensor DEF='Clock' loop='true'/><OrientationInterpolator DEF='Turn' key='0 1' keyValue='0 0 1 0 0 0 1 3'/>" +
                            route("Clock.fraction_changed", "Turn.set_fraction") + route("Turn.value_changed", "T.rotation");
  CHECK(hints("<ScreenGroup><Transform translation='150 0 0'><Transform DEF='T'><Shape><Box size='40 40 1'/></Shape></Transform>"
              "</Transform></ScreenGroup>" + clock).empty());
  CHECK(hints("<LayerSet order='1' activeLayer='1'><LayoutLayer><Viewpoint position='100 0 0'/><Layout containerField='layout'/>"
              "<Transform DEF='T'><Shape><Box size='.4 .4 .1'/></Shape></Transform></LayoutLayer></LayerSet>" + clock).empty());
  CHECK(hint("<NavigationInfo headlight='false'/>" + kBall) ==
        "every shape is black: NavigationInfo.headlight is FALSE and the scene has no light");
  CHECK(hints("<NavigationInfo headlight='false'/><DirectionalLight/>" + kBall).empty());
}

TEST_CASE("hints: a centre of rotation far from the scene") {
  const std::string far = "<Transform translation='100 0 0'>" + kBall + "</Transform>";
  const std::string view = "<Viewpoint DEF='V' position='100 0 10'";
  CHECK(hint(view + "/>" + far) ==
        "Viewpoint 'V'.centerOfRotation is 0 0 0, far from every shape, so turning the view in EXAMINE swings the "
        "scene out of it; the centre of the scene is at 100 0 0");
  CHECK(hints(view + " centerOfRotation='100 0 0'/>" + far).empty());
  CHECK(hints(view + " viewAll='true'/>" + far).empty());
  CHECK(hints(view + "/>" + far + kBall).empty()); // a shape at the origin
  CHECK(hints("<NavigationInfo type='\"WALK\"'/>" + view + "/>" + far).empty());
  // In the viewpoint's own frame.
  CHECK(hints("<Transform translation='100 0 0'><Viewpoint position='0 0 10'/></Transform>" + far).empty());
}

TEST_CASE("hints about shapes that draw nothing") {
  CHECK(hint(kBall + "<Shape><Appearance/></Shape>") == "Shape has no geometry, so it draws nothing");
  CHECK(hint(kBall + "<Shape><Appearance><Material transparency='1'/></Appearance><Box/></Shape>") ==
        "Shape is invisible: its Material has transparency 1 (0 is opaque, 1 is invisible)");
  // An invisible shape that a sensor uses is on purpose.
  CHECK(hints(kBall + "<Anchor url='\"#V\"'><Shape><Appearance><Material transparency='1'/></Appearance><Box/></Shape></Anchor>")
            .empty());
  const std::string back = "<IndexedFaceSet coordIndex='0 2 1 -1'><Coordinate point='0 0 0 1 0 0 0 1 0'/></IndexedFaceSet>";
  CHECK(hint("<Shape>" + back + "</Shape>") ==
        "Shape is invisible from every Viewpoint: all its faces are turned away, and solid is TRUE; "
        "reverse the vertex order or set solid='false'");
  CHECK(hint("<Viewpoint position='0 0 0'/><Shape DEF='Room'><Box size='9 9 9'/></Shape>") ==
        "Shape 'Room' is invisible: the Viewpoint is inside it, and with solid TRUE its faces show only from "
        "outside; move the Viewpoint or set solid='false'");
  CHECK(hint("<Transform scale='1 0 1'>" + kBall + "</Transform>") ==
        "Transform.scale is 1 0 1; a 0 on any axis hides the children");
}

TEST_CASE("hints about rotations") {
  CHECK(hint("<Transform rotation='0 1 0 90'>" + kBall + "</Transform>") ==
        "Transform.rotation has the angle 90, which is radians and more than a full turn; 90 degrees is 1.571");
  const auto turn = [&](const std::string &key, const std::string &values) {
    return hint("<Transform DEF='T'>" + kBall + "</Transform><TimeSensor DEF='Clock' loop='true'/>"
                "<OrientationInterpolator DEF='Turn' key='" + key + "' keyValue='" + values + "'/>" +
                route("Clock.fraction_changed", "Turn.set_fraction") + route("Turn.value_changed", "T.rotation"));
  };
  CHECK(turn("0 1", "0 1 0 0 0 1 0 6.2832").starts_with("OrientationInterpolator.keyValue turns by 6.283 between keys 0 and 1, a whole turn"));
  CHECK(turn("0 0.5 1", "0 1 0 0 0 1 0 3.1416 0 1 0 6.2832").find("runs backwards") != std::string::npos);
  CHECK(turn("0 0.5 1", "0 1 0 0 0 1 0 3.14159 0 1 0 6.28318").starts_with("0 hints"));
  // An axis that changes sign near half a turn, as in converted quaternions: it goes on forwards.
  CHECK(turn("0 1", "0 0 1 3.01 0 0 -1 3.01").starts_with("0 hints"));
}

TEST_CASE("hints about events that go nowhere") {
  CHECK(hint(kBall + "<TimeSensor DEF='Clock' loop='true'/>") == "TimeSensor 'Clock' drives nothing: no ROUTE starts at it");
  const std::string path = "<Transform DEF='T'>" + kBall + "</Transform><PositionInterpolator DEF='Path' key='0 1' "
                           "keyValue='0 0 0 1 0 0'/>" + route("Path.value_changed", "T.translation");
  CHECK(hint(path) == "PositionInterpolator 'Path' never runs: no ROUTE to its set_fraction");
  const std::string clocked = path + route("Clock.fraction_changed", "Path.set_fraction");
  CHECK(hint("<TimeSensor DEF='Clock'/>" + clocked).starts_with("TimeSensor 'Clock' does not keep running: loop is FALSE"));
  CHECK(hint("<TimeSensor DEF='Clock' loop='true' enabled='false'/>" + clocked) ==
        "TimeSensor 'Clock' never runs: enabled is FALSE and nothing sets it");
  CHECK(hint(kBall + "<Group><TouchSensor DEF='Touch'/></Group>")
            .starts_with("TouchSensor 'Touch' never reacts: a pointing sensor works on the shapes in the node that holds it"));
  CHECK(hint("<Transform DEF='T'>" + kBall + "</Transform><ProximitySensor DEF='Near'/>" +
             route("Near.position_changed", "T.translation")) ==
        "ProximitySensor 'Near' is never active: its size is 0 0 0, the default");
}

TEST_CASE("hints about Scripts") {
  const auto script = [&](const std::string &program) {
    return hint("<Group>" + kBall + "<TouchSensor DEF='Touch'/></Group><Script DEF='S'>"
                "<field name='go' type='SFTime' accessType='inputOnly'/><![CDATA[" + program + "]]></Script>" +
                route("Touch.touchTime", "S.go"));
  };
  CHECK(script("ecmascript: function onGo(t) { }") ==
        "Script input 'go' has no function of the same name, so its events do nothing; the program has onGo()");
  CHECK(script("ecmascript: function go(t) { }").starts_with("0 hints"));
  CHECK(script("ecmascript: go = function(t) { }").starts_with("0 hints"));
  CHECK(script("ecmascript: function eventsProcessed() { }").starts_with("0 hints"));
  CHECK(script("") == "Script 'S' has no program: no url and no source text");
  CHECK(script("ecmascript: function onGo(t) { Browser.print(t); }").find("the program has onGo()") != std::string::npos);
  CHECK(hint(kBall + "<TimeSensor DEF='Clock' loop='true'/><Script><![CDATA[ecmascript: "
                     "function initialize() { Browser.println(1); }]]></Script>").starts_with("TimeSensor 'Clock' drives nothing"));
  // A Script that can reach any node may start any of them.
  CHECK(hints(kBall + "<TimeSensor DEF='Clock' loop='true'/><Script><![CDATA[ecmascript: "
                      "function initialize() { Browser.currentScene; }]]></Script>")
            .empty());
}

TEST_CASE("hints about forces on particles without a mass") {
  const auto system = [](const std::string &mass) {
    return "<ParticleSystem><PointEmitter speed='1'" + mass + "/><ForcePhysicsModel force='0 -9.8 0'/></ParticleSystem>";
  };
  CHECK(hint(kBall + system("")) == "ForcePhysicsModel has no effect: the PointEmitter has mass 0, its default, and a "
                                    "force moves only particles with a mass");
  CHECK(hints(kBall + system(" mass='1'")).empty());
}

TEST_CASE("a mistake made many times is listed a few times and counted") {
  std::string scene = kBall;
  for (int i = 0; i < 9; ++i) scene += "<TimeSensor DEF='C" + std::to_string(i) + "' loop='true'/>";
  const auto all = hints(scene);
  REQUIRE(all.size() == 6);
  CHECK(all.back() == "4 more: nodes that drive nothing or never run");
}

TEST_CASE("no hint for what only looks like a mistake") {
  const std::string clear = "<Shape><Appearance><Material transparency='1'/></Appearance><Box/></Shape>";
  const std::string back = "<Shape><IndexedFaceSet coordIndex='0 2 1 -1'><Coordinate point='0 0 0 1 0 0 0 1 0'/>"
                           "</IndexedFaceSet></Shape>";
  const auto driven = [](const std::string &interpolator, const std::string &target) {
    return "<TimeSensor DEF='Clock' loop='true'/>" + interpolator + route("Clock.fraction_changed", "Path.set_fraction") +
           route("Path.value_changed", target);
  };
  const std::string turning = "<OrientationInterpolator DEF='Path' key='0 0.25 0.5 0.75 1' "
                              "keyValue='0 1 0 0 0 1 0 1.57 0 1 0 3.14 0 1 0 4.71 0 1 0 6.28'/>";
  const std::string going = "<PositionInterpolator DEF='Path' key='0 1' keyValue='0 0 -30 0 0 0'/>";
  // Points have a size in pixels.
  CHECK(hints("<Shape><PointSet><Coordinate point='0 0 0'/></PointSet></Shape>").empty());
  CHECK(hints("<Viewpoint position='0 0 2000'/><Shape><PointSet><Coordinate point='0 0 0 1 0 0'/></PointSet></Shape>").empty());
  // A Viewpoint carried by a Transform, and a shape that comes into view.
  CHECK(hints("<Transform DEF='V'><Viewpoint/></Transform>" + back + driven(turning, "V.rotation")).empty());
  CHECK(hints("<Transform DEF='V'><Group><Viewpoint position='0 0 -30'/></Group></Transform>" + kBall +
              driven(going, "V.translation")).empty());
  CHECK(hints("<Transform DEF='T' translation='100 0 0'>" + kBall + "</Transform>" + driven(going, "T.translation")).empty());
  CHECK(hints("<Transform DEF='T'><Transform translation='0 0 30'>" + kBall + "</Transform></Transform>" +
              driven(turning, "T.rotation")).empty());
  // Invisible touch targets and walls.
  CHECK(hints("<TouchSensor description='Open'/>" + clear).empty());
  CHECK(hints("<LayerSet activeLayer='1' order='1'><Layer><TouchSensor description='Open'/>" + clear + "</Layer></LayerSet>").empty());
  CHECK(hints(kBall + "<Collision>" + clear + "</Collision>").empty());
  // Several turns, in steps.
  CHECK(hints("<Transform DEF='T'>" + kBall + "</Transform>" +
              driven("<OrientationInterpolator DEF='Path' key='0 0.2 0.4 0.6 0.8 1' "
                     "keyValue='0 1 0 0 0 1 0 2 0 1 0 4 0 1 0 6 0 1 0 8 0 1 0 10'/>", "T.rotation")).empty());
  // Nodes that arrive by ROUTE.
  CHECK(hints("<Group DEF='G'><TouchSensor DEF='Touch'/></Group><Script DEF='S'><field name='go' type='SFTime' "
              "accessType='inputOnly'/><field name='made' type='MFNode' accessType='outputOnly'/><![CDATA[ecmascript: "
              "function go(t) { made = new MFNode(new SFNode('Shape{geometry Box{}}')); }]]></Script>" +
              route("Touch.touchTime", "S.go") + route("S.made", "G.addChildren")).empty());
}

TEST_CASE("hints in layers and PROTO instances") {
  const auto layer = [](const std::string &content) { return "<Layer>" + content + "</Layer>"; };
  CHECK(hint("<LayerSet activeLayer='1' order='1 2'>" + layer("<Viewpoint position='0 0 -9'/>" + kBall) +
             layer("<Viewpoint position='0 0 -50'/>" + kBall) + "</LayerSet>") ==
        "the scene opens on an empty view, with every shape behind it, in every layer");
  CHECK(hint("<LayerSet activeLayer='1' order='1 2'>" + layer("<TouchSensor DEF='Touch'/>") + layer(kBall) + "</LayerSet>")
            .starts_with("TouchSensor 'Touch' never reacts"));
  CHECK(hint(kBall + "<Group><TouchSensor DEF='Touch'/><PointLight/></Group>").starts_with("TouchSensor 'Touch' never reacts"));
  CHECK(hint("<ProtoDeclare name='Tilted'><ProtoBody><Transform rotation='0 1 0 45'>" + kBall +
             "</Transform></ProtoBody></ProtoDeclare><ProtoInstance name='Tilted'/>")
            .starts_with("Transform.rotation has the angle 45"));
  CHECK(hint("<Transform rotation='0 1 0 -720'>" + kBall + "</Transform>").ends_with("-720 degrees is -12.57"));
}

TEST_CASE("a declared unit for angles leaves the hints about interpolation") {
  const auto unit = [](const std::string &scene) {
    const auto doc = parse(("<X3D version='4.0' profile='Full'><head><unit category='angle' name='degree' "
                            "conversionFactor='0.017453'/></head><Scene>" + scene + "</Scene></X3D>").c_str());
    const auto session = sdk::RuntimeSession::create(doc);
    session->tick(0);
    return sdk::sceneHints(*session);
  };
  CHECK(unit("<Transform rotation='0 1 0 720'>" + kBall + "</Transform>").empty());
  const auto all = unit("<Transform DEF='T'>" + kBall + "</Transform><TimeSensor DEF='Clock' loop='true'/>"
                        "<OrientationInterpolator DEF='Turn' key='0 1' keyValue='0 1 0 0 0 1 0 360'/>" +
                        route("Clock.fraction_changed", "Turn.set_fraction") + route("Turn.value_changed", "T.rotation"));
  REQUIRE(all.size() == 1);
  CHECK(all.front().message.find("a whole turn") != std::string::npos);
}

TEST_CASE("hints about groups used many times") {
  constexpr int kMany = 5000;
  std::string scene = kBall + "<Group DEF='X'>";
  for (int i = 0; i < kMany; ++i) scene += "<Group/>";
  scene += "</Group>";
  for (int i = 0; i < kMany; ++i) scene += "<Group><Group USE='X'/></Group>";
  CHECK(hint(scene + "<Group><TouchSensor DEF='Touch'/><Group USE='X'/></Group>").starts_with("TouchSensor 'Touch' never reacts"));
}

TEST_CASE("hints about large scenes take no more than a pass over them") {
  constexpr int kMany = 20000;
  std::string scene = kBall + "<Group>";
  for (int i = 0; i < kMany; ++i) scene += "<TouchSensor/>";
  scene += "</Group><Script DEF='S'>";
  std::string program;
  for (int i = 0; i < kMany; ++i) {
    const std::string n = std::to_string(i);
    if (i < 2000) scene += "<field name='in" + n + "' type='SFTime' accessType='inputOnly'/>";
    program += "function f" + n + "(){}\n";
  }
  scene += "<![CDATA[ecmascript: " + program + "]]></Script>";
  const auto all = hints(scene);
  REQUIRE(all.size() == 7); // the sensors share a line and a message
  CHECK(all[0] == "Script input 'in0' has no function of the same name, so its events do nothing; the program has "
                  "f0(), f1(), f2(), f3(), f4() and 19995 more");
  CHECK(all[5] == "1995 more: Script inputs without a function");
}

TEST_CASE("asking for hints leaves the next delta alone") {
  const auto doc = parse("<X3D version='4.0' profile='Full'><Scene><Shape><Sphere/></Shape></Scene></X3D>");
  const auto session = sdk::RuntimeSession::create(doc);
  session->tick(0);
  CHECK(sdk::sceneHints(*session).empty());
  CHECK(session->extractor().delta().added.size() == 1);
  session->tick(1);
  CHECK(sdk::sceneHints(*session).empty());
  const auto next = session->extractor().delta();
  CHECK(next.added.empty());
  CHECK(next.removed.empty());
}

TEST_CASE("hints go by the ROUTEs the running scene has") {
  const auto doc = parse(("<X3D version='4.0' profile='Full'><Scene>"
                          "<TimeSensor DEF='Clock' loop='true'/>"
                          "<PositionInterpolator DEF='Path' key='0 1' keyValue='0 0 0 1 0 0'/>"
                          "<Transform DEF='T'>" + kBall + "</Transform>" +
                          route("Path.value_changed", "T.translation") + "</Scene></X3D>").c_str());
  const auto session = sdk::RuntimeSession::create(doc);
  session->tick(0);
  const auto node = [&](const char *def) { return session->scene().resolve(def).get(); };
  CHECK(sdk::sceneHints(*session).size() == 2);
  session->addRoute(node("Clock"), "fraction_changed", node("Path"), "set_fraction");
  CHECK(sdk::sceneHints(*session).empty());
  session->removeRoute(node("Path"), "value_changed", node("T"), "translation");
  CHECK(sdk::sceneHints(*session).size() == 1);
  session->addRoute(node("Path"), "value_changed", node("T"), "translation");
  CHECK(sdk::sceneHints(*session).empty());
  session->removeNode(nullptr, "", 2); // T, and with it what Path drives
  const auto left = sdk::sceneHints(*session);
  REQUIRE(left.size() == 2);
  CHECK(left[1].message == "PositionInterpolator 'Path' drives nothing: no ROUTE starts at it (line 1)");
}

TEST_CASE("a ROUTE to or from a file that is not loaded counts") {
  const std::string clock = "<TimeSensor DEF='Clock' loop='true'/>";
  const std::string flat = "<Transform DEF='T' scale='0 0 0'>" + kBall + "</Transform>";
  const std::string later = "<Inline DEF='I' load='false' url='\"child.x3d\"'/><IMPORT inlineDEF='I' importedDEF='N' AS='Far'/>";
  const std::string gone = "<ExternProtoDeclare name='P' url='\"gone.x3d#P\"'>"
                           "<field name='set_fraction' type='SFFloat' accessType='inputOnly'/>"
                           "<field name='value_changed' type='SFVec3f' accessType='outputOnly'/></ExternProtoDeclare>"
                           "<ProtoInstance name='P' DEF='Far'/>";
  for (const auto &file : {later, gone}) {
    CAPTURE(file);
    CHECK(hints(clock + kBall + file + route("Clock.fraction_changed", "Far.set_fraction")).empty());
    CHECK(hints(flat + file + route("Far.value_changed", "T.scale")).empty());
    CHECK_FALSE(hints(clock + flat + file).empty());
  }
}

TEST_CASE("a removed Inline no longer explains an empty picture") {
  const auto doc = parse("<X3D version='4.0' profile='Full'><Scene><Inline url='\"gone.x3d\"'/></Scene></X3D>");
  const auto session = sdk::RuntimeSession::create(doc);
  session->tick(0);
  CHECK(sdk::sceneHints(*session).empty());
  session->removeNode(nullptr, "", 0);
  CHECK(sdk::sceneHints(*session).size() == 1);
}

TEST_SUITE_END();
