// The running scene read back: its tree, places and ROUTEs in the author's
// terms, and the whole of it as text (RuntimeSession::authored, writeScene).
#include "RuntimeSession.hpp"
#include "Validate.hpp"
#include "X3DParse.hpp"
#include "doctest/doctest.h"
#include "x3d/nodes/Transform.hpp"

#include <algorithm>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

using namespace x3d::runtime;
using namespace x3d::core;
using x3d::codec::Encoding;

TEST_SUITE_BEGIN("scene_reading");

namespace {

// Lines of text, compared as one string so that a failure shows them.
struct Lines : std::vector<std::string> {
  using vector::vector;
  friend doctest::String toString(const Lines &lines) {
    std::string text;
    for (const auto &line : lines) text += "\n" + line;
    return text.c_str();
  }
};

std::unique_ptr<RuntimeSession> open(const std::string &body, SessionOptions options = {}) {
  auto session = RuntimeSession::create(
      x3d::codec::parseDocument("<X3D profile='Full' version='4.1'><Scene>" + body + "</Scene></X3D>"), std::move(options));
  session->tick(0);
  return session;
}

std::shared_ptr<X3DNode> named(RuntimeSession &session, const std::string &name) {
  auto node = session.scene().resolve(name);
  REQUIRE(node);
  return node;
}

std::string label(const X3DNode &node) {
  return node.nodeTypeName() + (node.getDEF().empty() ? "" : " " + node.getDEF());
}

std::string line(const SceneTreeRow &row) {
  return std::string(row.depth, ' ') + row.field + ":" + std::to_string(row.index) + " " + label(*row.node) +
         (row.more ? " +" : "") + (row.mountsScene ? " inline" : "") + (row.instance ? " is " + row.instance->name : "");
}

Lines tree(RuntimeSession &session, std::size_t depth = 100, const std::shared_ptr<X3DNode> &at = nullptr,
           std::size_t page = 1000) {
  Lines lines;
  std::string next;
  do {
    std::size_t room = page;
    next = session.authored().tree(at, depth, next, [&](const SceneTreeRow &row) {
      if (!room) return false;
      --room;
      lines.push_back(line(row));
      return true;
    });
  } while (!next.empty());
  return lines;
}

Lines routes(RuntimeSession &session) {
  Lines lines;
  for (const auto &route : session.authored().routes())
    lines.push_back(label(*route.from) + "." + route.fromField + " > " + label(*route.to) + "." + route.toField +
                    (route.mount ? " in " + route.mount->getDEF() : ""));
  std::ranges::sort(lines);
  return lines;
}

Lines places(RuntimeSession &session, const std::shared_ptr<X3DNode> &node) {
  Lines lines;
  const auto place = session.authored().placeOf(node);
  for (const auto &slot : place.slots)
    lines.push_back((slot.parent ? label(*slot.parent) : "scene") + "." + slot.field + ":" + std::to_string(slot.index));
  std::ranges::sort(lines);
  if (place.instance) lines.push_back("body of " + label(*place.instance));
  return lines;
}

const char *const kHut = R"(
  <ProtoDeclare name="Hut"><ProtoInterface>
      <field name="things" type="MFNode" accessType="inputOutput"/>
      <field name="sign" type="SFNode" accessType="initializeOnly"/>
      <field name="place" type="SFVec3f" accessType="inputOutput" value="0 0 0"/>
      <field name="open" type="SFBool" accessType="inputOnly"/>
      <field name="opened" type="SFTime" accessType="outputOnly"/>
    </ProtoInterface><ProtoBody>
      <Transform DEF="Walls"><IS><connect nodeField="translation" protoField="place"/></IS>
        <Shape><Box/></Shape>
        <Group DEF="Inside"><IS><connect nodeField="children" protoField="things"/></IS></Group>
        <Shape><Sphere/><Appearance><IS><connect nodeField="material" protoField="sign"/></IS></Appearance></Shape>
      </Transform>
      <BooleanTrigger DEF="Bell"/>
      <TimeTrigger DEF="Door"><IS><connect nodeField="set_boolean" protoField="open"/>
        <connect nodeField="triggerTime" protoField="opened"/></IS></TimeTrigger>
      <ROUTE fromNode="Door" fromField="triggerTime" toNode="Bell" toField="set_triggerTime"/>
    </ProtoBody></ProtoDeclare>)";

} // namespace

TEST_CASE("the tree lists PROTO instances by their interface, and Inline content") {
  SessionOptions options;
  options.inlineResolver = [](const std::vector<std::string> &, const std::string &) {
    return std::make_shared<Scene>(x3d::codec::parseDocument(
        "<X3D profile='Full' version='4.1'><Scene><Group DEF='Inner'><Shape/></Group><Shape/></Scene></X3D>").scene);
  };
  auto session = open(std::string(kHut) + R"(
    <Group DEF="Root"><Shape DEF="S"><Box/></Shape><Shape USE="S"/></Group>
    <ProtoInstance name="Hut" DEF="Home">
      <fieldValue name="things"><Group DEF="Table"><Shape DEF="Cup"/></Group><Shape USE="S"/></fieldValue>
      <fieldValue name="sign"><Material DEF="Red"/></fieldValue></ProtoInstance>
    <Inline DEF="Room" url='"a.x3d"'/>
    <Script DEF="Code"><field name="held" type="SFNode" accessType="initializeOnly"><Box/></field></Script>
    <StaticGroup><Shape/></StaticGroup>)", std::move(options));
  const Lines all{":0 Group Root", " children:0 Shape S", "  geometry:0 Box", " children:1 Shape S", "  geometry:0 Box",
                  ":1 Transform Home is Hut", " things:0 Group Table", "  children:0 Shape Cup", " things:1 Shape S",
                  "  geometry:0 Box", " sign:0 Material Red", ":2 Inline Room inline", " :0 Group Inner",
                  "  children:0 Shape", " :1 Shape", ":3 Script Code", " held:0 Box", ":4 StaticGroup"};
  CHECK(tree(*session) == all);
  CHECK(tree(*session, 0) == Lines{":0 Group Root +", ":1 Transform Home + is Hut", ":2 Inline Room + inline",
                                   ":3 Script Code +", ":4 StaticGroup"});
  CHECK(tree(*session, 1, named(*session, "Home")) ==
        Lines{":0 Transform Home is Hut", " things:0 Group Table +", " things:1 Shape S +", " sign:0 Material Red"});
  for (std::size_t page = 1; page <= all.size(); ++page) {
    CAPTURE(page);
    CHECK(tree(*session, 100, nullptr, page) == all);
  }
  const auto ignore = [](const SceneTreeRow &) { return true; };
  for (const char *bad : {"x", "0", "0.", "0.1/", "0.1x", "-1.0", "0.99999999999999999999999"})
    CHECK_THROWS_AS(session->authored().tree(nullptr, 2, bad, ignore), std::invalid_argument);

  CHECK(places(*session, named(*session, "S")) == Lines{"Group Root.children:0", "Group Root.children:1", "Transform Home.things:1"});
  CHECK(places(*session, named(*session, "Red")) == Lines{"Transform Home.sign:0"});
  CHECK(places(*session, named(*session, "Home")) == Lines{"scene.:1"});
  const auto inner = session->scene().expandedInlineScenes.begin()->second->rootNodes[0];
  CHECK(places(*session, inner) == Lines{"Inline Room.:0"});
  const auto &home = dynamic_cast<x3d::nodes::Transform &>(*named(*session, "Home"));
  CHECK(places(*session, home.getChildren()[0]) == Lines{"body of Transform Home"});
}

TEST_CASE("ROUTEs name interface fields, and those inside a PROTO body are left out") {
  auto session = open(std::string(kHut) + R"(
    <ProtoInstance name="Hut" DEF="Home"/><ProtoInstance name="Hut" DEF="Away"/>
    <TouchSensor DEF="Touch"/><TimeSensor DEF="Clock"/><PositionInterpolator DEF="Path"/>
    <ROUTE fromNode="Touch" fromField="isActive" toNode="Home" toField="open"/>
    <ROUTE fromNode="Home" fromField="opened" toNode="Clock" toField="startTime"/>
    <ROUTE fromNode="Path" fromField="value_changed" toNode="Away" toField="place"/>
    <ROUTE fromNode="Home" fromField="place_changed" toNode="Away" toField="set_place"/>)");
  CHECK(routes(*session) == Lines{"PositionInterpolator Path.value_changed > Transform Away.place",
                                  "TouchSensor Touch.isActive > Transform Home.open",
                                  "Transform Home.opened > TimeSensor Clock.startTime",
                                  "Transform Home.place > Transform Away.place"});
}

TEST_CASE("a scene edited while it runs is saved as it is now") {
  auto session = open(std::string(kHut) + R"(
    <Group DEF="Root"><Transform DEF="Lamp"/><Group><Shape><Box/></Shape></Group></Group>
    <ProtoInstance name="Hut" DEF="Home"/>
    <TouchSensor DEF="Touch"/><TimeSensor DEF="Clock"/>
    <ROUTE fromNode="Touch" fromField="touchTime" toNode="Clock" toField="set_startTime"/>
    <ROUTE fromNode="Touch" fromField="isActive" toNode="Home" toField="open"/>)");
  auto &ctx = session->context();
  const auto root = named(*session, "Root"), home = named(*session, "Home"), clock = named(*session, "Clock");
  const auto insert = [&](X3DNode *into, const std::string &field, const std::string &text) {
    std::vector<SceneTextProblem> problems;
    const auto made = session->createNodes(text, {}, 10, &problems);
    for (const auto &problem : problems) FAIL(problem.message);
    for (const auto &node : made) session->insertNode(into, field, 1000, node);
    return made;
  };
  // Two texts with the same names, one of them a PROTO of the scene's name.
  const std::string lamp = R"(<ProtoDeclare name="Hut"><ProtoInterface>
        <field name="tint" type="SFColor" accessType="inputOutput" value="1 1 1"/></ProtoInterface><ProtoBody>
        <Shape><Appearance><Material><IS><connect nodeField="diffuseColor" protoField="tint"/></IS></Material></Appearance>
        <Box/></Shape></ProtoBody></ProtoDeclare>
      <Transform DEF="Lamp" translation="1 2 3"><ProtoInstance name="Hut" DEF="Bulb"/></Transform>
      <PositionInterpolator DEF="Path"/>
      <ROUTE fromNode="Path" fromField="value_changed" toNode="Lamp" toField="translation"/>)";
  const auto first = insert(root.get(), "children", lamp), second = insert(home.get(), "things", lamp);
  session->addRoute(clock.get(), "fraction_changed", first[1].get(), "set_fraction");
  session->removeRoute(session->scene().resolve("Touch").get(), "touchTime", clock.get(), "startTime");
  const auto bulb = std::dynamic_pointer_cast<x3d::nodes::Transform>(second[0])->getChildren()[0];
  REQUIRE(ctx.writeField(bulb.get(), "tint", std::any(SFColor{0, 1, 0})) == FieldWriteResult::Ok);
  REQUIRE(ctx.writeField(home.get(), "place", std::any(SFVec3f{4, 5, 6})) == FieldWriteResult::Ok);
  session->insertNode(root.get(), "children", 0, first[0]); // a second place
  session->tick(1);

  const auto before = tree(*session);
  for (const auto encoding : {Encoding::XML, Encoding::ClassicVRML, Encoding::JSON}) {
    CAPTURE(int(encoding));
    std::vector<std::string> omitted;
    const auto text = session->writeScene(encoding, nullptr, &omitted);
    CAPTURE(text);
    CHECK(omitted.empty());
    CHECK(tree(*session) == before);
    CHECK(session->scene().protoDeclarations.size() == 1);

    auto loaded = RuntimeSession::create(x3d::codec::parseDocument(text, encoding));
    CHECK(loaded->document().readerWarnings.empty());
    CHECK(loaded->document().protoWarnings.empty());
    loaded->tick(0);
    CHECK(tree(*loaded) == Lines{":0 Group Root", " children:0 Transform Lamp_2", "  children:0 Shape Bulb is Hut_2",
                                 " children:1 Transform Lamp", " children:2 Group", "  children:0 Shape",
                                 "   geometry:0 Box", " children:3 Transform Lamp_2", "  children:0 Shape Bulb is Hut_2",
                                 " children:4 PositionInterpolator Path", ":1 Transform Home is Hut",
                                 " things:0 Transform Lamp_3", "  children:0 Shape Bulb_2 is Hut_2",
                                 " things:1 PositionInterpolator Path_2", ":2 TouchSensor Touch", ":3 TimeSensor Clock"});
    CHECK(routes(*loaded) == Lines{"PositionInterpolator Path.value_changed > Transform Lamp_2.translation",
                                   "PositionInterpolator Path_2.value_changed > Transform Lamp_3.translation",
                                   "TimeSensor Clock.fraction_changed > PositionInterpolator Path.set_fraction",
                                   "TouchSensor Touch.isActive > Transform Home.open"});
    CHECK(loaded->writeScene(encoding) == text);
  }

  // One node, in a document of its own.
  const auto part = session->writeScene(Encoding::XML, second[0]);
  auto alone = RuntimeSession::create(x3d::codec::parseDocument(part));
  CHECK(tree(*alone) == Lines{":0 Transform Lamp", " children:0 Shape Bulb is Hut"});
  CHECK(alone->writeScene(Encoding::XML) == part);
  CHECK(session->createNodes(part).size() == 1);
  CHECK_THROWS_AS(session->writeScene(Encoding::XML, std::dynamic_pointer_cast<x3d::nodes::Transform>(home)->getChildren()[0]),
                  std::invalid_argument);
  CHECK_THROWS_AS(session->writeScene(Encoding::XML, nullptr, nullptr, 300), std::length_error);
}

TEST_CASE("the text keeps UNITs and names what an Inline exports") {
  SessionOptions options;
  options.inlineResolver = [](const MFString &urls, const std::string &) -> std::shared_ptr<Scene> {
    if (urls.at(0) == "late.x3d") throw InlinePendingError(urls.at(0));
    return std::make_shared<Scene>(std::move(x3d::codec::parseDocument(
        "<X3D profile='Full' version='4.1'><Scene><Transform DEF='Arm'/><TimeSensor DEF='Beat'/>"
        "<ROUTE fromNode='Beat' fromField='isActive' toNode='Beat' toField='loop'/>"
        "<EXPORT localDEF='Arm'/><EXPORT localDEF='Beat' AS='Pulse'/></Scene></X3D>").scene));
  };
  const std::string head = "<X3D profile='Full' version='4.1'><head><unit category='length' name='foot' conversionFactor='0.5'/></head><Scene>";
  auto session = RuntimeSession::create(x3d::codec::parseDocument(head + R"(
      <ProtoDeclare name="Sign"><ProtoInterface><field name="at" type="SFVec3f" accessType="inputOutput" value="0 0 0"/></ProtoInterface>
        <ProtoBody><Transform><IS><connect nodeField="translation" protoField="at"/></IS></Transform></ProtoBody></ProtoDeclare>
      <Inline DEF="Robot" url='"robot.x3d"'/><Inline DEF="Late" url='"late.x3d"'/>
      <IMPORT inlineDEF="Robot" importedDEF="Arm" AS="RobotArm"/><IMPORT inlineDEF="Late" importedDEF="Thing"/>
      <PositionInterpolator DEF="Path"/><Transform DEF="Box" translation="4 0 0"/>
      <ProtoInstance DEF="Post" name="Sign"><fieldValue name="at" value="2 0 0"/></ProtoInstance>
      <ROUTE fromNode="Path" fromField="value_changed" toNode="RobotArm" toField="translation"/>
      <ROUTE fromNode="Path" fromField="value_changed" toNode="Thing" toField="translation"/></Scene></X3D>)"), options);
  for (int i = 0; i < 2; ++i) session->tick(i);
  const auto robot = named(*session, "Robot");
  std::shared_ptr<X3DNode> beat;
  session->authored().tree(robot, 1, "", [&](const SceneTreeRow &row) {
    if (row.node->nodeTypeName() == "TimeSensor") beat = row.node;
    return true;
  });
  REQUIRE(beat);
  session->addRoute(beat.get(), "isPaused", named(*session, "Box").get(), "visible");
  (void)session->context().postEvent(named(*session, "Box").get(), "translation", SFVec3f{3, 0, 0});
  (void)session->context().postEvent(named(*session, "Post").get(), "at", SFVec3f{5, 0, 0});
  session->tick(2);

  std::vector<std::string> omitted;
  const auto text = session->writeScene(Encoding::XML, nullptr, &omitted);
  CAPTURE(text);
  CHECK(omitted.empty());
  CHECK(text.find("conversionFactor") != std::string::npos);
  CHECK(text.find("translation=\"6 0 0\"") != std::string::npos);
  CHECK(text.find("10 0 0") != std::string::npos);
  CHECK(text.find("importedDEF=\"Pulse\"") != std::string::npos);
  CHECK(text.find("toNode=\"Thing\"") != std::string::npos);
  auto loaded = RuntimeSession::create(x3d::codec::parseDocument(text), options);
  for (int i = 0; i < 2; ++i) loaded->tick(i);
  CHECK(tree(*loaded) == tree(*session));
  CHECK(routes(*loaded) == routes(*session));
  CHECK(std::dynamic_pointer_cast<x3d::nodes::Transform>(named(*loaded, "Box"))->getTranslation().x == 3);
  CHECK(loaded->writeScene() == text);
}

TEST_CASE("A PROTO field that leads to enumerated fields keeps its values") {
  const auto session = open(R"(<ProtoDeclare name="Label"><ProtoInterface>
      <field name="look" type="SFString" accessType="inputOutput" value="ITALIC"/>
      <field name="place" type="MFString" accessType="inputOutput" value='"END" "FIRST"'/></ProtoInterface>
      <ProtoBody><Shape><Text><FontStyle><IS><connect nodeField="style" protoField="look"/>
        <connect nodeField="justify" protoField="place"/></IS></FontStyle></Text></Shape></ProtoBody></ProtoDeclare>
      <ProtoInstance DEF="Tag" name="Label"/>)");
  (void)session->context().postEvent(named(*session, "Tag").get(), "look", SFString("BOLD"));
  (void)session->context().postEvent(named(*session, "Tag").get(), "place", MFString{"MIDDLE", "BEGIN"});
  session->tick(1);
  const auto text = session->writeScene();
  CAPTURE(text);
  CHECK(text.find("<fieldValue name=\"look\" value=\"BOLD\"/>") != std::string::npos);
  CHECK(text.find("MIDDLE") != std::string::npos);
  CHECK(RuntimeSession::create(x3d::codec::parseDocument(text))->writeScene() == text);
}

TEST_CASE("Every scene of the suite is written as text that loads as the same scene") {
  std::size_t scenes = 0;
  for (const auto &entry : std::filesystem::recursive_directory_iterator(X3D_SCENE_SUITE_DIR)) {
    if (entry.path().extension() != ".x3d") continue;
    CAPTURE(entry.path().string());
    ++scenes;
    const auto load = [&](X3DDocument doc) {
      SessionOptions options;
      options.baseUrl = entry.path().parent_path().string();
      return RuntimeSession::create(std::move(doc), std::move(options));
    };
    const auto session = load(x3d::codec::parseFile(entry.path().string()));
    for (const double now : {1000.0, 1000.5, 1001.0}) session->tick(now);
    std::vector<std::string> omitted;
    const auto text = session->writeScene(Encoding::XML, nullptr, &omitted);
    CHECK(Lines(omitted.begin(), omitted.end()) == Lines{});
    CHECK(load(x3d::codec::parseDocument(text))->writeScene() == text);
  }
  CHECK(scenes > 400);
}

TEST_SUITE_END();

TEST_CASE("the text declares the version that its content needs") {
  const auto world = [](const std::string &version) {
    return RuntimeSession::create(x3d::codec::parseDocument("<X3D profile='Full' version='" + version + R"('><Scene>
        <Group DEF="Root"/><Shape><IndexedFaceSet DEF="Mesh" coordIndex="0 1 2 -1"><Coordinate point="0 0 0 1 0 0 0 1 0"/></IndexedFaceSet></Shape>
        <ProximitySensor DEF="Near" size="1 1 1"/></Scene></X3D>)"));
  };
  const auto insert = [](RuntimeSession &session, const std::string &text) {
    for (const auto &node : session.createNodes(text)) session.insertNode(nullptr, "", 1000, node);
  };
  const auto problems = [](const std::string &text, Encoding encoding) {
    std::string all;
    for (const auto &w : x3d::codec::parseDocument(text, encoding).readerWarnings) all += w.detail + "\n";
    return all;
  };
  const auto declared = [](RuntimeSession &session) {
    return x3d::codec::parseDocument(session.writeScene()).version;
  };
  CHECK(declared(*world("4.0")) == "4.0");
  auto session = world("4.0");
  SUBCASE("a node") { insert(*session, "<EnvironmentLight intensity='0.5'/>"); }
  SUBCASE("a field") { insert(*session, "<TimeSensor reverse='true'/>"); }
  SUBCASE("a node-valued field") {
    const auto tangents = session->createNodes("<Tangent vector='1 0 0 1 1 0 0 1 1 0 0 1'/>");
    session->insertNode(named(*session, "Mesh").get(), "tangent", 0, tangents.at(0));
  }
  SUBCASE("a value") {
    REQUIRE(session->context().writeField(named(*session, "Near").get(), "size", std::any(SFVec3f{-1, -1, -1})) ==
            FieldWriteResult::Ok);
  }
  SUBCASE("a PROTO body") {
    insert(*session, "<ProtoDeclare name='Sky'><ProtoBody><EnvironmentLight/></ProtoBody></ProtoDeclare><ProtoInstance name='Sky'/>");
  }
  SUBCASE("a PROTO inside a PROTO body") {
    insert(*session, "<ProtoDeclare name='Out'><ProtoBody><Group><ProtoDeclare name='Sky'><ProtoBody><EnvironmentLight/>"
                     "</ProtoBody></ProtoDeclare></Group></ProtoBody></ProtoDeclare><ProtoInstance name='Out'/>");
  }
  session->tick(1);
  CHECK(declared(*session) == "4.1");
  CHECK(session->document().version == "4.0");
  for (const auto encoding : {Encoding::XML, Encoding::ClassicVRML, Encoding::JSON}) {
    CAPTURE(int(encoding));
    CHECK(problems(session->writeScene(encoding), encoding) == "");
  }
  // A 4.x header would change what 3.x content means.
  auto old = world("3.3");
  insert(*old, "<Shape><Appearance><PhysicalMaterial/></Appearance><Box/></Shape>");
  CHECK(declared(*old) == "3.3");
  // A later 3.x does not.
  auto older = world("3.0");
  insert(*older, "<ColorDamper/>");
  CHECK(declared(*older) == "3.2");
}

TEST_CASE("the text has an IMPORT before a ROUTE from what it imports") {
  const auto document = x3d::codec::parseDocument(R"(<X3D profile='Full' version='4.0'><Scene>
      <Inline DEF='Room' url='"room.x3d"'/><IMPORT inlineDEF='Room' importedDEF='T' AS='Clock'/>
      <TimeSensor DEF='Own'/><ROUTE fromNode='Clock' fromField='isActive' toNode='Own' toField='enabled'/>
      </Scene></X3D>)");
  const auto errors = [](const x3d::runtime::X3DDocument &doc) {
    std::string all;
    for (const auto &d : x3d::runtime::validate(doc).diagnostics)
      if (d.severity == x3d::runtime::DiagnosticSeverity::Error) all += d.message + "\n";
    return all;
  };
  CHECK(errors(document) == "");
  auto session = RuntimeSession::create(document);
  for (const auto encoding : {Encoding::XML, Encoding::ClassicVRML, Encoding::JSON}) {
    CAPTURE(int(encoding));
    CHECK(errors(x3d::codec::parseDocument(session->writeScene(encoding), encoding)) == "");
  }
}
