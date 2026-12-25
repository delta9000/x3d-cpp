// update.structure and the send op: what they do, what an editor may not do
// with them, and their limits.
#include "harness.hpp"

#include "SceneNames.hpp"
#include "x3d/nodes/BooleanToggle.hpp"
#include "x3d/nodes/ImageTexture.hpp"
#include "x3d/nodes/Transform.hpp"
#include "x3d/nodes/Viewpoint.hpp"

#include <doctest/doctest.h>

#include <set>
#include <string>
#include <vector>

using namespace x3drc_test;
namespace rc = x3d::x3drc;
using x3d::nodes::X3DNode;

namespace {

const char *const kEditors = R"({"structure":"editor","tokens":{"obs":"observer","op":"operator","ed":"editor","adm":"admin"},
  "expose":[{"at":"Lamp","fields":["intensity"]},{"type":"Viewpoint","fields":["set_bind"]}]})";

const char *const kRoom = R"(<X3D profile='Full' version='4.1'><Scene>
  <ProtoDeclare name='Hut'><ProtoInterface><field name='things' type='MFNode' accessType='inputOutput'/>
      <field name='look' type='SFNode' accessType='inputOutput'/></ProtoInterface>
    <ProtoBody><Transform><Group><IS><connect nodeField='children' protoField='things'/></IS></Group>
      <Shape><IS><connect nodeField='appearance' protoField='look'/></IS></Shape>
      <Shape><IS><connect nodeField='appearance' protoField='look'/></IS></Shape></Transform></ProtoBody></ProtoDeclare>
  <Transform DEF='Room'><Shape DEF='Table'><Appearance/><Box/></Shape></Transform>
  <Transform DEF='Shelf'/><PointLight DEF='Lamp'/><TouchSensor DEF='Button'/>
  <TimeSensor DEF='Clock' enabled='false'/>
  <ProtoInstance DEF='Home' name='Hut'><fieldValue name='things'><Group DEF='Bed'/></fieldValue></ProtoInstance>
  <Inline DEF='Yard' url='"yard.x3d"'/>
  <Script DEF='Code'><field name='held' type='MFNode' accessType='inputOutput'/><field name='in' type='SFTime' accessType='inputOnly'/></Script>
  <Shape><Appearance><ImageTexture DEF='Tex' url='"a.png"'/></Appearance></Shape>
  <MetadataString DEF='Note'/><Group DEF='Notes'><MetadataString DEF='Chain'/></Group>
  <MicrophoneSource DEF='Mic' containerField='children'/>
  <EspduTransform DEF='Net'/>
  <ROUTE fromNode='Chain' fromField='value_changed' toNode='Tex' toField='set_url'/>
</Scene></X3D>)";

x3d::sdk::SessionOptions yard() {
  x3d::sdk::SessionOptions options;
  options.baseUrl = "https://world.example/room/";
  options.inlineResolver = [](const x3d::core::MFString &, const std::string &) {
    return std::make_shared<x3d::runtime::Scene>(std::move(
        x3d::sdk::parseDocument("<X3D profile='Full' version='4.1'><Scene><Transform DEF='Tree'><Group DEF='Nest'/></Transform><BooleanFilter DEF='F'/><BooleanToggle DEF='T'/>"
                                "<ROUTE fromNode='F' fromField='inputTrue' toNode='T' toField='set_boolean'/></Scene></X3D>",
                                x3d::sdk::Encoding::XML).scene));
  };
  return options;
}

struct World : Harness {
  explicit World(const char *policy = kEditors, rc::Limits limits = {}, std::function<void(const std::string &)> audit = {})
      : Harness(limits, kRoom, policy, std::move(audit), yard()) {
    rt->scene().nodeBaseUrls.clear(); // the document came without a base; the session has one
    tick();
  }
  std::string saved() { return rt->writeScene(); }
  X3DNode *node(const char *def) { return rt->scene().resolve(def).get(); }
};

std::string insert(const std::string &text, const std::string &more = "") {
  return R"({"edit":"insert","text":)" + [&] {
    std::string out = "\"";
    for (char c : text) {
      if (c == '"' || c == '\\') out += '\\';
      if (c == '\n') out += "\\n";
      else out += c;
    }
    return out + "\"";
  }() + (more.empty() ? "" : "," + more) + "}";
}

Msg ask(Client &c, const std::string &edits, const std::string &ops = "") {
  return c.call("update.structure", R"({"edits":[)" + edits + "]" + (ops.empty() ? "" : R"(,"ops":[)" + ops + "]") + "}");
}

/// The outcome of a request once its tick has run: the params of its status.
Msg settled(Client &c, const std::string &edits, const std::string &ops = "") {
  const auto reply = ask(c, edits, ops);
  if (!result(reply)) {
    MESSAGE(error(reply)->member("message")->str());
    return nullptr;
  }
  c.h.tick();
  auto got = c.take("update.status");
  if (got.empty()) return nullptr;
  c.kept.push_back(got.back());
  return got.back();
}

const JsonValue *done(const Msg &status, std::size_t edit = 0) {
  const auto *p = params(status);
  if (!p || str(p, "state") != "processed") {
    if (p && p->member("error")) MESSAGE(p->member("error")->member("message")->str());
    return nullptr;
  }
  return &p->member("edits")->at(edit);
}

/// The kind a request is refused with, at admission or at its tick.
std::string refusal(Client &c, const std::string &edits, const std::string &ops = "") {
  const auto reply = ask(c, edits, ops);
  if (error(reply)) return errorKind(reply);
  c.h.tick();
  const auto got = c.take("update.status");
  const auto *p = got.empty() ? nullptr : params(got.back());
  if (!p || str(p, "state") != "failed") return "taken";
  CHECK(str(p, "effects") == "none");
  return str(p->member("error")->member("data"), "kind");
}

std::string handleOf(Client &c, const std::string &def) {
  const auto found = c.call("scene.query", R"({"name":")" + def + "\"}");
  const auto &nodes = result(found)->member("nodes")->array();
  return nodes.empty() ? "" : str(&nodes[0], "h");
}

const std::string kSpinning = R"(<Transform DEF='RedBox' translation='0 1 0'>
  <Shape><Appearance><Material diffuseColor='1 0 0'/></Appearance><Box/></Shape>
  <TouchSensor DEF='Touch'/><TimeSensor DEF='Turn' cycleInterval='2'/>
  <OrientationInterpolator DEF='Spin' key='0 0.5 1' keyValue='0 1 0 0 0 1 0 3.1416 0 1 0 6.2832'/>
</Transform>
<ROUTE fromNode='Touch' fromField='touchTime' toNode='Turn' toField='startTime'/>
<ROUTE fromNode='Turn' fromField='fraction_changed' toNode='Spin' toField='set_fraction'/>
<ROUTE fromNode='Spin' fromField='value_changed' toNode='RedBox' toField='rotation'/>)";

} // namespace

TEST_CASE("x3drc edit: a box that spins, wired to a button, moved, removed and put back") {
  std::vector<std::string> log;
  World w(kEditors, {}, [&](const std::string &line) { log.push_back(line); });
  Client c(w), other(w);
  const auto hello = c.hello("ed");
  REQUIRE(result(hello));
  REQUIRE(result(other.hello("ed")));
  CHECK(num(result(hello)->member("limits"), "maxEdits") == 64);
  REQUIRE(result(other.call("events.subscribe", R"({"structure":true})")));

  auto status = settled(c, insert(kSpinning, R"("as":"box","into":"Room")") +
                               R"(,{"edit":"addRoute","from":"Button#touchTime","to":"$box::Turn#startTime"})",
                        R"({"op":"set","at":"$box#scale","value":[2,2,2]})");
  const auto *made = done(status);
  REQUIRE(made);
  const auto box = str(&made->member("nodes")->at(0), "h");
  CHECK(str(&made->member("nodes")->at(0), "type") == "Transform");
  CHECK(str(made, "into") == handleOf(c, "Room"));
  CHECK(str(made, "field") == "children");
  CHECK(made->member("names")->object().size() == 4);
  CHECK(str(made->member("names"), "RedBox") == box);
  CHECK_FALSE(made->member("local"));
  CHECK(params(status)->member("ops")->at(0).str() == "applied");
  CHECK(other.take("events.structure").size() == 1);
  CHECK_FALSE(handleOf(other, "Spin").empty());

  // Both buttons start the clock, and the box turns.
  auto &rt = *w.rt;
  auto *red = dynamic_cast<x3d::nodes::Transform *>(w.node("RedBox"));
  REQUIRE(red);
  CHECK(red->getScale().x == 2);
  rt.context().postOutputEvent(w.node("Button"), "touchTime", x3d::core::SFTime(w.now + 0.01));
  w.tick();
  w.now += 0.5;
  w.tick();
  CHECK(red->getRotation().angle > 0.5);

  // Moving it keeps its handle, and a field set in the same request arrives with it.
  status = settled(c, R"({"edit":"move","node":"RedBox","into":"Shelf"})", R"({"op":"set","at":"RedBox#translation","value":[0,0,5]})");
  REQUIRE(done(status));
  CHECK(str(done(status), "into") == handleOf(c, "Shelf"));
  CHECK(handleOf(c, "RedBox") == box);
  CHECK(red->getTranslation().z == 5);
  const float before = red->getRotation().angle;
  w.now += 0.2;
  w.tick();
  CHECK(red->getRotation().angle > before);

  // Removing it frees its names. The session that did it can put it back.
  const auto whole = w.saved();
  REQUIRE(result(c.call("events.subscribe", R"({"select":[{"at":"RedBox#rotation"}]})")));
  status = settled(c, R"({"edit":"remove","node":"RedBox"})");
  REQUIRE(done(status));
  CHECK(str(done(status)->member("removed"), "h") == box);
  CHECK(c.take("events.lost").size() == 1);
  CHECK(handleOf(c, "RedBox").empty());
  CHECK(handleOf(other, "Spin").empty());
  CHECK(refusal(c, R"({"edit":"remove","node":"$)" + box + "\"}") == "stale_handle");
  CHECK(refusal(other, R"({"edit":"insert","node":"$)" + box + "\"}") != "taken");
  status = settled(c, R"({"edit":"insert","node":"$)" + box + R"(","into":"Shelf"})");
  REQUIRE(done(status));
  CHECK(handleOf(c, "RedBox") == box);
  CHECK_FALSE(handleOf(other, "Spin").empty());
  CHECK(result(c.call("scene.describe", R"({"at":"$)" + box + "\"}")));
  // Its ROUTEs are back too, those to the rest of the scene included.
  CHECK(result(c.call("scene.routes", R"({"at":"Turn"})"))->member("routes")->array().size() == 3);
  const float still = red->getRotation().angle;
  w.tick();
  rt.context().postOutputEvent(w.node("Button"), "touchTime", x3d::core::SFTime(w.now + 0.01));
  w.tick();
  w.now += 0.3;
  w.tick();
  CHECK(red->getRotation().angle != still);

  bool accepted = false, processed = false;
  for (const auto &line : log) {
    accepted |= line.starts_with("accepted submission=u-1 ") && line.ends_with("ops=1 edits=2 nodes=8");
    processed |= line.starts_with("processed submission=u-1 ") && line.ends_with("edits=2 ops=applied");
  }
  CHECK(accepted);
  CHECK(processed);
}

TEST_CASE("x3drc edit: places") {
  World w;
  Client c(w);
  REQUIRE(result(c.hello("ed")));
  // Before a sibling, whose parent need not be named; several roots keep their order.
  auto status = settled(c, insert("<Group DEF='A'/><Group DEF='B'/>", R"("before":"Table")"));
  REQUIRE(done(status));
  CHECK(str(done(status), "into") == handleOf(c, "Room"));
  const auto list = [&](const char *def) {
    std::string out;
    for (const auto &child : w.rt->childNodes(w.node(def), "children"))
      out += x3d::runtime::scene_names::defNameOf(w.rt->scene(), child.get()) + " ";
    return out;
  };
  CHECK(list("Room") == "A B Table ");
  // The roots; one node in two places; which one an edit means.
  status = settled(c, R"({"edit":"move","node":"A"},{"edit":"insert","node":"Table","into":"Shelf"})");
  REQUIRE(done(status));
  CHECK_FALSE(done(status)->member("into"));
  CHECK_FALSE(done(status)->member("field"));
  CHECK(refusal(c, R"({"edit":"remove","node":"Table"})") == "placement_changed");
  REQUIRE(done(settled(c, R"({"edit":"remove","node":"Table","from":{"into":"Room"}})")));
  CHECK(list("Room") == "B ");
  CHECK(list("Shelf") == "Table ");
  CHECK(refusal(c, R"({"edit":"remove","node":"Table","from":{"into":"Room"}})") == "placement_changed");
  CHECK(refusal(c, R"({"edit":"remove","node":"Table","from":{"into":"Shelf","field":"children","index":1}})") == "placement_changed");
  REQUIRE(done(settled(c, R"({"edit":"insert","node":"Table","into":"Room"},{"edit":"remove","node":"Table","all":true})")));
  CHECK(list("Room") == "B ");
  CHECK(list("Shelf") == "");

  // A PROTO instance is changed through its interface, which can feed two body fields.
  status = settled(c, insert("<Group DEF='Chair'/>", R"("into":"Home","field":"things","before":"Bed")") + "," +
                          insert("<Appearance DEF='Paint'/>", R"("into":"Home","field":"look")"));
  REQUIRE(done(status));
  CHECK(str(done(status), "field") == "things");
  CHECK(str(done(status), "into") == handleOf(c, "Home"));
  REQUIRE(done(settled(c, R"({"edit":"remove","node":"Paint"},{"edit":"move","node":"Chair","into":"Room"})")));
  CHECK(list("Room") == "B Chair ");
  CHECK(refusal(c, insert("<Group/>", R"("into":"Home")")) == "not_found"); // children belongs to the body
  const auto inside = c.call("scene.read", R"({"fields":["Home#children"]})");
  const auto body = "\"$" + str(&result(inside)->member("fields")->at(0).member("value")->at(0), "$ref") + "\"";
  CHECK(refusal(c, insert("<Group/>", "\"into\":" + body)) == "refused");
  CHECK(refusal(c, R"({"edit":"remove","node":)" + body + "}") == "refused");

  // The content of an Inline belongs to its file; the Inline itself is a node like any other.
  CHECK(refusal(c, insert("<Group/>", R"("into":"Yard::Tree")")) == "refused");
  CHECK(refusal(c, R"({"edit":"move","node":"Yard::Nest","into":"Room"})") == "refused");
  CHECK(refusal(c, R"({"edit":"addRoute","from":"Button#isActive","to":"Yard::Tree#visible"})") == "refused");
  REQUIRE(done(settled(c, R"({"edit":"move","node":"Yard","into":"Room"})")));

  // What the scene's rules refuse.
  CHECK(refusal(c, insert("<Box/>", R"("into":"Room","field":"children")")) == "refused");
  CHECK(refusal(c, insert("<Group/>", R"("into":"Room","field":"kids")")) == "not_found");
  CHECK(refusal(c, insert("<Group/>", R"("into":"Room","field":"translation")")) == "type_mismatch");
  CHECK(refusal(c, R"({"edit":"move","node":"Room","into":"B"})") == "containment_cycle");
  REQUIRE(done(settled(c, insert("<Shape DEF='S'><Box/></Shape>"))));
  CHECK(refusal(c, insert("<Sphere/>", R"("into":"S")")) == "occupied");
  CHECK(refusal(c, R"({"edit":"addRoute","from":"Button#isActive","to":"Clock#startTime"})") == "invalid_route");
  CHECK(refusal(c, R"({"edit":"addRoute","from":"Button#isActive","to":"Clock#nothing"})") == "not_found");
  CHECK(refusal(c, R"({"edit":"removeRoute","from":"Button#touchTime","to":"Clock#startTime"})") == "invalid_route");
  REQUIRE(done(settled(c, R"({"edit":"addRoute","from":"Button#touchTime","to":"Clock#startTime"})")));
  REQUIRE(done(settled(c, R"({"edit":"removeRoute","from":"Button#touchTime","to":"Clock#startTime"})")));
}

TEST_CASE("x3drc edit: requests that make no sense") {
  World w;
  Client c(w);
  REQUIRE(result(c.hello("ed")));
  const auto code = [&](const std::string &params) { return errorCode(c.call("update.structure", params)); };
  for (const char *params :
       {"{}", R"({"edits":[]})", R"({"edits":{}})", R"({"edits":[1]})", R"({"edits":[{"edit":"insert","text":"<Group/>"}],"x":1})",
        R"({"edits":[{"edit":"copy","node":"Room"}]})", R"({"edits":[{"edit":"insert"}]})",
        R"({"edits":[{"edit":"insert","text":"<Group/>","node":"Room"}]})", R"({"edits":[{"edit":"insert","text":3}]})",
        R"({"edits":[{"edit":"insert","text":"<Group/>","from":{}}]})", R"({"edits":[{"edit":"insert","text":"<Group/>","as":"n-4"}]})",
        R"({"edits":[{"edit":"insert","text":"<Group/>","as":""}]})", R"({"edits":[{"edit":"insert","node":"Room","as":"r"}]})",
        R"({"edits":[{"edit":"insert","text":"<Group/><Group/>","as":"two"}]})",
        R"({"edits":[{"edit":"insert","text":"<Group/>","as":"g"},{"edit":"insert","text":"<Group/>","as":"g"}]})",
        R"({"edits":[{"edit":"move"}]})", R"({"edits":[{"edit":"move","node":"Room#children"}]})",
        R"({"edits":[{"edit":"remove","node":"Room","all":true,"from":{}}]})", R"({"edits":[{"edit":"remove","node":"Room","all":1}]})",
        R"({"edits":[{"edit":"remove","node":"Room","from":{"at":"x"}}]})", R"({"edits":[{"edit":"addRoute","from":"Room","to":"Room"}]})",
        R"({"edits":[{"edit":"move","node":"$a::b::c"}]})", R"({"edits":[{"edit":"remove","node":"Room"}],"ops":{}})"})
    CHECK_MESSAGE(code(params) == -32602, params);
  CHECK(code(R"({"edits":[{"edit":"remove","node":"$box"}]})") == -32013);
  CHECK(code(R"({"edits":[{"edit":"remove","node":"$n-1::Lamp"}]})") == -32013);
  CHECK(code("{\"edits\":[" + insert("<Group DEF='A'/>", R"("as":"g")") + R"(,{"edit":"remove","node":"$g::B"}]})") == -32013);

  // The refusal names the edit or the op, and nothing has changed.
  const auto before = w.saved();
  const auto bad = ask(c, insert("<Group/>") + R"(,{"edit":"move","node":"Nobody"})");
  CHECK(str(error(bad)->member("data"), "list") == "edits");
  CHECK(num(error(bad)->member("data"), "op") == 1);
  const auto badOp = ask(c, insert("<Group/>"), R"({"op":"set","at":"Lamp#on","value":true},{"op":"set","at":"Lamp#on","value":3})");
  CHECK(str(error(badOp)->member("data"), "list") == "ops");
  CHECK(num(error(badOp)->member("data"), "op") == 1);
  w.tick();
  CHECK(w.saved() == before);
}

TEST_CASE("x3drc edit: text that the reader would have to repair is refused with its line") {
  World w;
  Client c(w);
  REQUIRE(result(c.hello("ed")));
  const auto problems = [&](const std::string &text) {
    const auto reply = ask(c, insert(text));
    CHECK(errorKind(reply) == "invalid_scene_text");
    return error(reply) ? error(reply)->member("data")->member("problems") : nullptr;
  };
  const auto *list = problems("<Shape>\n <Appearance><Material difuseColor='1 0 0'/></Appearance>\n <Bax/>\n</Shape>");
  REQUIRE(list);
  CHECK(list->array().size() == 2);
  std::set<int> lines;
  for (const auto &one : list->array()) lines.insert(int(num(&one, "line")));
  CHECK(lines == std::set<int>{2, 3});
  list = problems("<Group>\n<TimeSensor DEF='T'/>\n<ROUTE fromNode='T' fromField='isActive' toNode='Clock' toField='enabled'/></Group>");
  REQUIRE(list); // the text does not see the nodes of the world
  CHECK(num(&list->at(0), "line") == 3);
  CHECK(problems("<Group>\n<Shape></Group>"));
  CHECK(problems(""));
  CHECK(problems("<Material diffuseColor='red'/>"));
  CHECK(problems("<ProtoInstance name='Hut'/>")); // nor its PROTOs
  std::string many;
  for (int i = 0; i < 60; ++i) many += "<Group no='1'/>";
  const auto reply = ask(c, insert(many));
  CHECK(error(reply)->member("data")->member("problems")->array().size() == 50);
  CHECK(error(reply)->member("data")->member("more"));
  // Every encoding will do.
  REQUIRE(done(settled(c, insert("DEF Cv Transform { children Shape { geometry Box { size 1 2 3 } } }"))));
  REQUIRE(done(settled(c, insert(R"({"X3D":{"@profile":"Full","@version":"4.1","Scene":{"-children":[{"Transform":{"@DEF":"Js"}}]}}})"))));
  CHECK_FALSE(handleOf(c, "Cv").empty());
  CHECK_FALSE(handleOf(c, "Js").empty());
}

TEST_CASE("x3drc edit: a request that no longer fits the scene changes nothing") {
  World w;
  Client a(w), b(w);
  REQUIRE(result(a.hello("ed")));
  REQUIRE(result(b.hello("ed")));
  REQUIRE(result(ask(a, R"({"edit":"remove","node":"Shelf"})")));
  REQUIRE(result(ask(b, insert("<Group DEF='Lost'/>") + R"(,{"edit":"move","node":"Table","into":"Shelf"})",
                     R"({"op":"set","at":"Lamp#intensity","value":0.25})")));
  w.tick();
  const auto before = w.saved();
  w.tick();
  auto got = b.take("update.status");
  REQUIRE(got.size() == 2);
  const auto *p = params(got[1]);
  CHECK(str(p, "state") == "failed");
  CHECK(str(p, "effects") == "none");
  const auto *data = p->member("error")->member("data");
  CHECK(str(data, "kind") == "placement_changed");
  CHECK(str(data, "reason") == "node_left");
  CHECK(num(data, "op") == 1);
  CHECK(w.saved() == before);
  CHECK(handleOf(b, "Lost").empty());

  // An op that no longer fits refuses the edits with it.
  REQUIRE(result(ask(a, R"({"edit":"remove","node":"Lamp"})")));
  REQUIRE(result(ask(b, insert("<Group DEF='Lost'/>"), R"({"op":"set","at":"Lamp#intensity","value":0.25})")));
  w.tick();
  w.tick();
  got = b.take("update.status");
  REQUIRE(got.size() == 2);
  CHECK(str(params(got[1]), "state") == "failed");
  CHECK(str(params(got[1])->member("error")->member("data"), "list") == "ops");
  CHECK(handleOf(b, "Lost").empty());

  // An edit that only an earlier one in the queue makes possible is taken.
  REQUIRE(result(ask(a, insert("<Shape DEF='S'><Box DEF='Old'/></Shape>"))));
  w.tick();
  a.take("update.status");
  REQUIRE(result(ask(a, R"({"edit":"remove","node":"Old"})")));
  REQUIRE(result(ask(b, insert("<Sphere DEF='New'/>", R"("into":"S")"))));
  w.tick();
  w.tick();
  CHECK_FALSE(handleOf(b, "New").empty());
}

TEST_CASE("x3drc edit: DEF names in use, or in the policy, stay with the text") {
  World w(R"({"structure":"editor","tokens":{"ed":"editor","op":"operator"},"expose":[{"at":"Lamp","fields":["intensity"]}]})");
  Client c(w), op(w);
  REQUIRE(result(c.hello("ed")));
  REQUIRE(result(op.hello("op")));
  const auto lamp = handleOf(c, "Lamp"), room = handleOf(c, "Room");
  auto status = settled(c, insert("<Group DEF='Room'/><Group DEF='Mine'/>"));
  REQUIRE(done(status));
  REQUIRE(done(status)->member("local"));
  CHECK(done(status)->member("local")->array().size() == 1);
  CHECK(done(status)->member("names")->object().size() == 2);
  CHECK(handleOf(c, "Room") == room);
  REQUIRE(done(settled(c, R"({"edit":"remove","node":"Lamp"})")));
  status = settled(c, insert("<PointLight DEF='Lamp'/>"));
  REQUIRE(done(status));
  CHECK(done(status)->member("local"));
  CHECK(errorKind(op.call("scene.read", R"({"fields":["Lamp#intensity"]})")).empty());
  CHECK(handleOf(c, "Lamp").empty());
  // The node the policy meant takes its name and its rule again.
  REQUIRE(done(settled(c, R"({"edit":"insert","node":"$)" + lamp + "\"}")));
  CHECK(handleOf(c, "Lamp") == lamp);
  CHECK(result(op.call("scene.read", R"({"fields":["Lamp#intensity"]})"))->member("fields")->at(0).member("value"));
}

TEST_CASE("x3drc edit: send reaches inputOnly fields") {
  World w;
  Client c(w), op(w);
  REQUIRE(result(c.hello("ed")));
  REQUIRE(result(op.hello("op")));
  // An inserted Viewpoint does not take the view by itself.
  auto status = settled(c, insert("<Viewpoint DEF='Cam' position='1 2 3'/>", R"("as":"cam")"),
                        R"({"op":"send","at":"$cam#set_bind","value":true},{"op":"set","at":"$cam#description","value":"Mine"})");
  REQUIRE(done(status));
  CHECK(params(status)->member("ops")->array().size() == 2);
  const auto *cam = dynamic_cast<const x3d::nodes::Viewpoint *>(w.node("Cam"));
  REQUIRE(cam);
  CHECK(cam->getIsBound());
  // Also in update.submit, by the rules of the policy.
  REQUIRE(result(op.call("update.submit", R"({"ops":[{"op":"send","at":"Cam#set_bind","value":false}]})")));
  w.tick();
  CHECK_FALSE(cam->getIsBound());
  const auto kind = [&](Client &who, const std::string &op) { return errorKind(who.call("update.submit", R"({"ops":[)" + op + "]}")); };
  const auto fields = c.call("scene.describe", R"({"at":"Cam#set_bind"})");
  CHECK(result(fields)->member("fields")->at(0).member("writable")->boolean);
  CHECK(kind(op, R"({"op":"send","at":"Lamp#intensity","value":1})") == "access");
  CHECK(kind(c, R"({"op":"set","at":"Cam#set_bind","value":true})") == "access");
  CHECK(kind(c, R"({"op":"send","at":"Cam#isBound","value":true})") == "access");
  CHECK(kind(c, R"({"op":"send","at":"Cam#set_bind","value":"yes"})") == "invalid_value");
  CHECK(kind(c, R"({"op":"send","at":"Room#addChildren","value":[]})") == "access");
  CHECK(kind(c, R"({"op":"send","at":"Code#in","value":1})") == "denied");
  // Stored values come before events, whatever their order in the request.
  REQUIRE(done(settled(c, insert("<BooleanToggle DEF='Flip'/>"))));
  REQUIRE(result(c.call("update.submit", R"({"ops":[{"op":"send","at":"Flip#set_boolean","value":true},{"op":"set","at":"Flip#toggle","value":true}]})")));
  w.tick();
  CHECK_FALSE(dynamic_cast<const x3d::nodes::BooleanToggle *>(w.node("Flip"))->getToggle());
}

TEST_CASE("x3drc edit: who may") {
  for (const auto &[structure, may] : std::vector<std::pair<std::string, std::set<std::string>>>{
           {"", {}}, {R"("structure":"editor",)", {"ed", "adm"}}, {R"("structure":"admin",)", {"adm"}}}) {
    const std::string &policy = structure; // Clang 14 cannot capture a structured binding
    CAPTURE(policy);
    World w(("{" + policy + R"("tokens":{"obs":"observer","op":"operator","ed":"editor","adm":"admin"}})").c_str());
    for (const char *token : {"obs", "op", "ed", "adm"}) {
      CAPTURE(token);
      Client c(w);
      const auto hello = c.hello(token);
      bool granted = false;
      for (const auto &one : result(hello)->member("granted")->array()) granted |= one.str() == "update.structure";
      CHECK(granted == may.contains(token));
      CHECK(refusal(c, insert("<Group/>")) == (may.contains(token) ? "taken" : "denied"));
    }
  }
  for (const char *policy : {R"({"structure":"operator"})", R"({"structure":true})", R"({"urls":["http"]})", R"({"urls":["https://a.example"]})",
                             R"({"urls":["://x/"]})", R"({"urls":"data:"})"})
    CHECK_THROWS_MESSAGE(rc::Policy::parse(policy), policy);
}

// An editor may rearrange or delete what the author wrote. It may not bring in
// or change code, urls, microphones or network endpoints, by any way.
TEST_CASE("x3drc edit: every way around an editor's rights is refused") {
  World w;
  Client ed(w), adm(w);
  REQUIRE(result(ed.hello("ed")));
  REQUIRE(result(adm.hello("adm")));
  const auto before = w.saved();
  const std::vector<std::string> contents{
      "<Script/>", "<Script><![CDATA[ecmascript: function initialize() {}]]></Script>",
      "<Shape><Appearance><ComposedShader language='GLSL'/></Appearance></Shape>",
      "<Shape><Appearance><ProgramShader/></Appearance></Shape>", "<Shape><Appearance><PackagedShader/></Appearance></Shape>",
      "<Inline/>", "<Inline url='\"x.x3d\"'/>", "<Shape><InlineGeometry/></Shape>",
      "<EspduTransform/>", "<ReceiverPdu/>", "<SignalPdu/>", "<TransmitterPdu/>", "<DISEntityManager/>",
      "<MicrophoneSource/>", "<StreamAudioSource/>", "<StreamAudioDestination/>", "<Anchor url='\"x.x3d\"'/>",
      "<Shape><Appearance><ImageTexture url='\"x.png\"'/></Appearance></Shape>",
      "<Background backUrl='\"x.png\"'/>", "<Sound><AudioClip url='\"x.wav\"'/></Sound>",
      "<GeoLOD child1Url='\"x.x3d\"'/>", "<Group><LoadSensor><ImageTexture url='\"x.png\"' containerField='children'/></LoadSensor></Group>"};
  for (const auto &content : contents) {
    CAPTURE(content);
    const auto direct = refusal(ed, insert(content));
    CHECK(direct == "denied");
    // In the body of a PROTO, beside its first node, in a default value and in a value it does not use.
    CHECK(refusal(ed, insert("<ProtoDeclare name='P'><ProtoBody><Group>" + content + "</Group></ProtoBody></ProtoDeclare><ProtoInstance name='P'/>")) == "denied");
    CHECK(refusal(ed, insert("<ProtoDeclare name='P'><ProtoBody><Group/><Group>" + content + "</Group></ProtoBody></ProtoDeclare><ProtoInstance name='P'/>")) == "denied");
    CHECK(refusal(ed, insert("<ProtoDeclare name='P'><ProtoInterface><field name='c' type='MFNode' accessType='inputOutput'><Group>" + content +
                             "</Group></field></ProtoInterface><ProtoBody><Group><IS><connect nodeField='children' protoField='c'/></IS></Group></ProtoBody></ProtoDeclare><ProtoInstance name='P'/>")) == "denied");
    CHECK(refusal(ed, insert("<ProtoDeclare name='P'><ProtoInterface><field name='c' type='MFNode' accessType='inputOutput'/></ProtoInterface>"
                             "<ProtoBody><Group/></ProtoBody></ProtoDeclare><ProtoInstance name='P'><fieldValue name='c'><Group>" + content + "</Group></fieldValue></ProtoInstance>")) == "denied");
  }
  const std::string external = "<ExternProtoDeclare name='E' url='\"e.x3d#E\"'/><Group/>";
  CHECK(refusal(ed, insert(external)) == "denied");
  CHECK(refusal(ed, insert("<ProtoDeclare name='P'><ProtoBody><Group><MetadataSet containerField='metadata'><MetadataString value='\"x\"'/></MetadataSet></Group>"
                           "</ProtoBody></ProtoDeclare><ExternProtoDeclare name='E' url='\"e.x3d#E\"'/><ProtoInstance name='E'/>")) == "denied");
  // An instance names the url: IS brings it to the texture.
  const std::string picture = "<ProtoDeclare name='Pic'><ProtoInterface><field name='file' type='MFString' accessType='inputOutput'/></ProtoInterface><ProtoBody>"
                              "<Shape><Appearance><ImageTexture><IS><connect nodeField='url' protoField='file'/></IS></ImageTexture></Appearance></Shape></ProtoBody></ProtoDeclare>";
  CHECK(refusal(ed, insert(picture + "<ProtoInstance name='Pic'><fieldValue name='file' value='\"x.png\"'/></ProtoInstance>")) == "denied");
  // ROUTEs: in the text, to an interface field, to a new node, onward from one that is there.
  const std::string empty = "<Shape><Appearance><ImageTexture DEF='New'/></Appearance></Shape><MetadataString DEF='From' value='\"x.png\"'/>";
  CHECK(refusal(ed, insert("<Group>" + empty + "</Group><ROUTE fromNode='From' fromField='value' toNode='New' toField='url'/>")) == "denied");
  CHECK(refusal(ed, insert(picture + "<Group><ProtoInstance name='Pic' DEF='New'/><MetadataString DEF='From'/></Group>"
                           "<ROUTE fromNode='From' fromField='value' toNode='New' toField='file'/>")) == "denied");
  CHECK(refusal(ed, insert("<Group>" + empty + "</Group>", R"("as":"g")") + R"(,{"edit":"addRoute","from":"$g::From#value","to":"$g::New#url"})") == "denied");
  CHECK(refusal(ed, R"({"edit":"addRoute","from":"Note#value","to":"Tex#set_url"})") == "denied");
  CHECK(refusal(ed, R"({"edit":"addRoute","from":"Note#value","to":"Chain#value"})") == "denied");
  CHECK(refusal(ed, R"({"edit":"removeRoute","from":"Chain#value","to":"Tex#url"})") == "denied");
  CHECK(refusal(ed, R"({"edit":"addRoute","from":"Button#isActive","to":"Mic#enabled"})") == "denied");
  CHECK(refusal(ed, R"({"edit":"addRoute","from":"Button#isActive","to":"Tex#load"})") == "denied");
  // The nodes that a Script or a shader holds.
  CHECK(refusal(ed, insert("<Group/>", R"("into":"Code","field":"held")")) == "denied");
  CHECK(refusal(ed, R"({"edit":"move","node":"Table","into":"Code","field":"held"})") == "denied");
  // A write in the same request.
  CHECK(refusal(ed, insert("<Group>" + empty + "</Group>", R"("as":"g")"), R"({"op":"set","at":"$g::New#url","value":["x.png"]})") == "denied");
  CHECK(w.saved() == before);

  // None of this holds an admin, whose EXTERNPROTO has to load all the same.
  for (const auto &content : contents) CHECK_MESSAGE(refusal(adm, insert(content)) == "taken", content);
  CHECK(refusal(adm, insert(external)) == "taken");
  CHECK(refusal(adm, insert(external + "<ProtoInstance name='E'/>")) == "invalid_scene_text");
  CHECK(refusal(adm, insert("<Group/>", R"("into":"Code","field":"held")")) == "taken");
  CHECK(refusal(adm, R"({"edit":"addRoute","from":"Note#value","to":"Tex#url"})") == "taken");

  // What an editor may do with the author's code: use it, move it, remove it.
  CHECK(refusal(ed, R"({"edit":"addRoute","from":"Button#touchTime","to":"Code#in"})") == "taken");
  CHECK(refusal(ed, R"({"edit":"move","node":"Code","into":"Room"})") == "taken");
  const auto code = handleOf(ed, "Code");
  CHECK(refusal(ed, R"({"edit":"remove","node":"Code"})") == "taken");
  CHECK(refusal(ed, R"({"edit":"insert","node":"$)" + code + "\"}") == "taken");
  CHECK(refusal(ed, insert("<Group/>", R"("into":"Net")")) == "taken");
}

TEST_CASE("x3drc edit: the policy's urls") {
  World w(R"({"structure":"editor","tokens":{"ed":"editor"},"urls":["data:","https://world.example/room/art/"]})");
  Client c(w);
  REQUIRE(result(c.hello("ed")));
  const auto texture = [&](const std::string &url) { return refusal(c, insert("<Shape><Appearance><ImageTexture url='\"" + url + "\"'/></Appearance></Shape>")); };
  for (const char *url : {"data:image/png;base64,AAAA", "art/a.png", "./art/a%20b.png", "https://world.example/room/art/deep/a.png"})
    CHECK_MESSAGE(texture(url) == "taken", url);
  for (const char *url : {"a.png", "art/../a.png", "art/%2e%2e/a.png", "art/%2E./a.png", "art\\..\\..\\a.png", "https://world.example/room/artful/a.png",
                          "https://world.example.evil.example/room/art/a.png", "http://world.example/room/art/a.png", "file:///etc/passwd", "/etc/passwd",
                          "//evil.example/art/", "art/a%2Fb.png"})
    CHECK_MESSAGE(texture(url) == "denied", url);
  CHECK(texture("data:image/png;base64,AAAA\" \"b.png") == "denied"); // every url of the list
  CHECK(refusal(c, insert("<Anchor url='\"data:model/x3d+xml,x\"'/>")) == "denied");
  CHECK(refusal(c, insert("<Script url='\"data:text/javascript,x\"'/>")) == "denied");
  CHECK(refusal(c, insert("<Inline url='\"art/a.x3d\"'/>")) == "denied");
  // The same for a write, and scene.describe says that there is one.
  const auto set = [&](const std::string &value) {
    const auto reply = c.call("update.submit", R"({"ops":[{"op":"set","at":"Tex#url","value":)" + value + "}]}");
    w.tick();
    return errorKind(reply);
  };
  CHECK(set(R"(["art/b.png"])").empty());
  CHECK(dynamic_cast<const x3d::nodes::ImageTexture *>(w.node("Tex"))->getUrl() == x3d::core::MFString{"art/b.png"});
  CHECK(set(R"(["b.png"])") == "denied");
  CHECK(set(R"(["art/b.png","b.png"])") == "denied");
  CHECK(errorKind(c.call("update.submit", R"({"ops":[{"op":"append","at":"Tex#url","value":"b.png"}]})")) == "denied");
  const auto d = c.call("scene.describe", R"({"at":"Tex#url"})");
  CHECK(result(d)->member("fields")->at(0).member("writable")->boolean);
  CHECK(errorKind(c.call("update.submit", R"({"ops":[{"op":"set","at":"Chain#value","value":["art/b.png"]}]})")) == "denied"); // a ROUTE carries anything
}

TEST_CASE("x3drc edit: limits") {
  rc::Limits limits;
  limits.maxClientNodes = 3000;
  limits.maxClientPlacements = 30000;
  limits.maxClientBytes = 1u << 20;
  limits.maxClientRoutes = 40;
  World w(kEditors, limits);
  Client c(w);
  REQUIRE(result(c.hello("ed")));
  const auto limit = [&](const std::string &edits, const std::string &ops = "") {
    const auto reply = ask(c, edits, ops);
    if (result(reply)) w.tick();
    c.take("update.status");
    return error(reply) ? str(error(reply)->member("data"), "limit") : std::string();
  };
  CHECK(limit(insert("<!--" + std::string(300000, 'x') + "--><Group/>")) == "maxEditTextBytes");
  std::string many;
  for (int i = 0; i < 2100; ++i) many += "<Group/>";
  CHECK(limit(insert(many)) == "maxEditNodes");
  CHECK(limit(insert(many.substr(0, 8 * 1100)) + "," + insert(many.substr(0, 8 * 1100))) == "maxEditNodes");
  std::string edits = insert("<Group/>");
  for (int i = 0; i < 64; ++i) edits += "," + insert("<Group/>");
  CHECK(limit(edits) == "maxEdits");
  // A PROTO that holds ten of the one before it, and so on.
  std::string bomb = "<ProtoDeclare name='P0'><ProtoBody><Group/></ProtoBody></ProtoDeclare>";
  for (int i = 1; i < 9; ++i) {
    bomb += "<ProtoDeclare name='P" + std::to_string(i) + "'><ProtoBody><Group>";
    for (int k = 0; k < 10; ++k) bomb += "<ProtoInstance name='P" + std::to_string(i - 1) + "'/>";
    bomb += "</Group></ProtoBody></ProtoDeclare>";
  }
  CHECK(limit(insert(bomb + "<ProtoInstance name='P8'/>")) == "maxEditNodes");

  // Few nodes that stand in very many places: in one text, edit by edit in one
  // request, and one request after the other.
  std::string use = "<Group DEF='G0'/>";
  for (int i = 1; i < 25; ++i)
    use = "<Group DEF='G" + std::to_string(i) + "'>" + use + "<Group USE='G" + std::to_string(i - 1) + "'/></Group>";
  CHECK(limit(insert(use)) == "maxEditPlacements");
  std::string twice = insert("<Group/>", R"("as":"g0")");
  for (int i = 1; i < 20; ++i) {
    const auto n = std::to_string(i), below = std::to_string(i - 1);
    twice += "," + insert("<Group/>", R"("as":"g)" + n + "\"") + R"(,{"edit":"insert","node":"$g)" + below + R"(","into":"$g)" + n +
             R"("},{"edit":"insert","node":"$g)" + below + R"(","into":"$g)" + n + "\"}";
  }
  CHECK(limit(twice) == "maxEditPlacements");
  std::string chain;
  for (int i = 0; i < 20; ++i) chain += "<Group DEF='H" + std::to_string(i) + "'/>";
  REQUIRE(done(settled(c, insert(chain))));
  std::string stopped;
  for (int i = 1; i < 20 && stopped.empty(); ++i) {
    const std::string node = R"({"edit":"insert","node":"H)" + std::to_string(i - 1) + R"(","into":"H)" + std::to_string(i) + "\"}";
    stopped = limit(node + "," + node);
  }
  CHECK(!stopped.empty());

  // Nesting by one request after the other.
  std::string nest = "<Group/>";
  for (int i = 0; i < 700; ++i) nest = "<Group>" + nest + "</Group>";
  nest.insert(6, " DEF='Top'");
  auto deep = insert(nest);
  REQUIRE(done(settled(c, deep)));
  const auto bottom = [&] {
    std::shared_ptr<X3DNode> at = w.rt->scene().resolve("Top");
    for (auto next = w.rt->childNodes(at.get(), "children"); !next.empty(); next = w.rt->childNodes(at.get(), "children")) at = next[0];
    w.rt->scene().defs["Bottom"] = at;
    return 0;
  };
  bottom();
  CHECK(limit(insert(nest, R"("into":"Bottom")")) == "nesting");
  REQUIRE(done(settled(c, R"({"edit":"remove","node":"Top"})")));

  // ROUTEs and data. A write to a client's own node counts as well.
  std::string wires;
  for (int i = 0; i < 41; ++i) wires += std::string(i ? "," : "") + R"({"edit":"addRoute","from":"Button#touchTime","to":"Clock#startTime"})";
  CHECK(limit(wires) == "maxClientRoutes");
  std::string points = "[0", text;
  for (int i = 1; i < 300000; ++i) points += ",0";
  REQUIRE(done(settled(c, insert("<Shape DEF='Cloud'><PointSet><Coordinate DEF='Pts'/></PointSet></Shape><Shape><PointSet><Coordinate DEF='Pts2'/></PointSet></Shape>"))));
  CHECK(limit(insert("<Group/>"), R"({"op":"set","at":"Pts#point","value":)" + points + "]}") == "");
  CHECK(num(result(c.call("session.ping")), "tick") > 0);

  // Coming and going leaves room for more.
  std::string block;
  for (int i = 0; i < 1000; ++i) block += "<Group/>";
  for (int i = 0; i < 80; ++i) {
    const auto status = settled(c, insert("<Group DEF='Block'>" + block + "</Group>"));
    REQUIRE_MESSAGE(done(status), i);
    REQUIRE(done(settled(c, R"({"edit":"remove","node":"Block"})")));
    // A session keeps what it removed last for a while; another one starts without.
    c.call("session.close");
    w.tick();
    c.ch = w.server->open({});
    REQUIRE(result(c.hello("ed")));
  }
}

TEST_CASE("x3drc edit: the last nodes a session removed can come back") {
  World w;
  Client c(w);
  REQUIRE(result(c.hello("ed")));
  std::vector<std::string> gone;
  for (int i = 0; i < 40; ++i) {
    REQUIRE(done(settled(c, insert("<Group DEF='G'/>"))));
    gone.push_back(handleOf(c, "G"));
    REQUIRE(done(settled(c, R"({"edit":"remove","node":"G"})")));
  }
  CHECK(refusal(c, R"({"edit":"insert","node":"$)" + gone[7] + "\"}") == "stale_handle");
  CHECK(refusal(c, R"({"edit":"insert","node":"$)" + gone[8] + "\"}") == "taken");
  CHECK(handleOf(c, "G") == gone[8]);
  CHECK(refusal(c, R"({"edit":"insert","node":"$)" + gone[39] + "\"}") == "taken"); // its name is taken by now
  CHECK(handleOf(c, "G") == gone[8]);
  // A ROUTE comes back with the later of its ends. Until then it still counts for what an editor may do.
  REQUIRE(done(settled(c, insert("<TimeSensor DEF='T1'/><TimeSensor DEF='T2'/><ROUTE fromNode='T1' fromField='isActive' toNode='T2' toField='enabled'/>"))));
  const auto t1 = handleOf(c, "T1"), t2 = handleOf(c, "T2");
  const auto routes = [&] { return result(c.call("scene.routes"))->member("routes")->array().size(); };
  const auto all = routes();
  REQUIRE(done(settled(c, R"({"edit":"remove","node":"T1"})")));
  REQUIRE(done(settled(c, R"({"edit":"remove","node":"T2"})")));
  REQUIRE(done(settled(c, R"({"edit":"insert","node":"$)" + t1 + "\"}")));
  CHECK(routes() == all - 1);
  REQUIRE(done(settled(c, R"({"edit":"insert","node":"$)" + t2 + "\"}")));
  CHECK(routes() == all);
  const auto tex = handleOf(c, "Tex");
  REQUIRE(done(settled(c, R"({"edit":"remove","node":"Tex"})")));
  CHECK(routes() == all - 1);
  CHECK(refusal(c, R"({"edit":"addRoute","from":"Note#value","to":"Chain#value"})") == "denied");
  CHECK(errorKind(c.call("update.submit", R"({"ops":[{"op":"set","at":"Chain#value","value":["a.png"]}]})")) == "denied");
  REQUIRE(done(settled(c, insert("<Shape><Appearance DEF='Look'/></Shape>"))));
  REQUIRE(done(settled(c, R"({"edit":"insert","node":"$)" + tex + R"(","into":"Look"})")));
  CHECK(routes() == all);
  // The ROUTEs inside an instance and an Inline run again.
  REQUIRE(done(settled(c, insert("<ProtoDeclare name='Latch'><ProtoInterface><field name='poke' type='SFBool' accessType='inputOnly'/>"
                                 "<field name='state' type='SFBool' accessType='inputOutput'/></ProtoInterface><ProtoBody><Group>"
                                 "<BooleanFilter DEF='F'><IS><connect nodeField='set_boolean' protoField='poke'/></IS></BooleanFilter>"
                                 "<BooleanToggle DEF='T'><IS><connect nodeField='toggle' protoField='state'/></IS></BooleanToggle></Group>"
                                 "<ROUTE fromNode='F' fromField='inputTrue' toNode='T' toField='set_boolean'/></ProtoBody></ProtoDeclare>"
                                 "<ProtoInstance name='Latch' DEF='Wired'/>"))));
  for (const std::string def : {"Wired", "Yard"}) {
    CAPTURE(def);
    const auto h = handleOf(c, def);
    const auto part = [&](const char *interfaceField, const char *inYard) {
      if (def == "Yard") return w.rt->scene().expandedInlineScenes.at(w.rt->scene().resolve("Yard"))->resolve(inYard).get();
      return w.rt->context().protoInterfaceField(w.node("Wired"), interfaceField, false)->targets.at(0).node;
    };
    const auto poke = [&] {
      w.rt->context().postEvent(part("poke", "F"), "set_boolean", true);
      w.tick();
      return dynamic_cast<const x3d::nodes::BooleanToggle *>(part("state", "T"))->getToggle();
    };
    CHECK(poke());
    REQUIRE(done(settled(c, R"({"edit":"remove","node":")" + def + "\"}")));
    REQUIRE(done(settled(c, R"({"edit":"insert","node":"$)" + h + "\"}")));
    w.tick();
    CHECK_FALSE(poke());
  }
  // Removed and put back by requests that wait together.
  REQUIRE(result(ask(c, R"({"edit":"remove","node":"Room"})")));
  REQUIRE(result(ask(c, R"({"edit":"insert","node":"Room","into":"Shelf"})")));
  w.tick();
  w.tick();
  CHECK_FALSE(handleOf(c, "Room").empty());
}
