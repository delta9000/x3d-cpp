// X3DRC and the structure of the scene: scene.tree, scene.routes, scene.export,
// what scene.describe adds for editors, and events.structure.
#include "harness.hpp"

#include <doctest/doctest.h>

#include "x3d/nodes/StaticGroup.hpp"
#include "x3d/nodes/X3DGroupingNode.hpp"

#include <algorithm>
#include <chrono>
#include <functional>
#include <map>
#include <random>
#include <set>
#include <tuple>

using namespace x3drc_test;
namespace rc = x3d::x3drc;
using x3d::nodes::X3DNode;

namespace {

const char *const kTokens = R"({"tokens":{"obs":"observer","op":"operator","ed":"editor"},"expose":[{"type":"Transform","fields":["*"]}]})";

const char *const kWorldText = R"(<X3D profile='Full' version='4.1'><Scene>
  <ProtoDeclare name='Hut'><ProtoInterface><field name='things' type='MFNode' accessType='inputOutput'/>
      <field name='open' type='SFBool' accessType='inputOnly'/></ProtoInterface>
    <ProtoBody><Transform><Group DEF='Inside'><IS><connect nodeField='children' protoField='things'/></IS></Group>
      <Transform><IS><connect nodeField='set_bboxDisplay' protoField='open'/></IS></Transform></Transform></ProtoBody></ProtoDeclare>
  <Transform DEF='Room' translation='10 0 0'><Shape DEF='Table'><Appearance/><Box size='2 1 4'/></Shape>
    <Group DEF='Shelf'/></Transform>
  <Inline DEF='Yard' url='"yard.x3d"'/>
  <ProtoInstance DEF='Home' name='Hut'><fieldValue name='things'><Group DEF='Bed'/></fieldValue></ProtoInstance>
  <Group DEF='Again'><Shape USE='Table'/></Group>
  <TouchSensor DEF='Touch'/><TimeSensor DEF='Clock' enabled='false'/>
  <ROUTE fromNode='Touch' fromField='touchTime' toNode='Clock' toField='startTime'/>
  <ROUTE fromNode='Touch' fromField='isActive' toNode='Home' toField='open'/>
</Scene></X3D>)";

x3d::sdk::SessionOptions withYard() {
  x3d::sdk::SessionOptions options;
  options.inlineResolver = [](const x3d::core::MFString &, const std::string &) {
    return std::make_shared<x3d::runtime::Scene>(std::move(x3d::sdk::parseDocument(
        "<X3D profile='Full' version='4.1'><Scene><Group><Transform DEF='Tree'/><Transform/></Group><TimeSensor DEF='Wind' loop='true'/>"
        "<ROUTE fromNode='Wind' fromField='isActive' toNode='Tree' toField='visible'/></Scene></X3D>",
        x3d::sdk::Encoding::XML).scene));
  };
  return options;
}

std::string at(const std::string &handle) { return R"("at":"$)" + handle + "\""; }

/// Every row of a paged list.
std::vector<const JsonValue *> all(Client &c, const std::string &method, const char *list, const std::string &params,
                                   int limit) {
  std::vector<const JsonValue *> rows;
  std::string cursor;
  do {
    const auto page = c.call(method, "{" + params + (params.empty() ? "" : ",") + R"("limit":)" + std::to_string(limit) +
                                         (cursor.empty() ? "" : R"(,"cursor":")" + cursor + "\"") + "}");
    REQUIRE(result(page));
    const auto &got = result(page)->member(list)->array();
    CHECK(got.size() <= std::size_t(limit));
    for (const auto &row : got) rows.push_back(&row);
    cursor = str(result(page), "next");
    CHECK((cursor.empty() || !got.empty()));
  } while (!cursor.empty());
  return rows;
}

using Row = std::tuple<std::string, int, std::string>; // field, index, handle

/// What a client that shows a tree holds: the rows below each node it has seen.
struct Mirror {
  Client &c;
  std::string sub;
  std::map<std::string, std::vector<Row>> below; // "" holds the roots
  int resyncs = 0, named = 0;

  explicit Mirror(Client &client) : c(client) {
    sub = str(result(c.call("events.subscribe", R"({"structure":true})")), "subscription");
    REQUIRE(!sub.empty());
    read("");
  }

  void read(const std::string &node) {
    std::vector<Row> rows;
    std::vector<std::string> unseen;
    const auto got = all(c, "scene.tree", "rows", node.empty() ? R"("depth":0)" : at(node) + R"(,"depth":1)", 3);
    for (const auto *row : got) {
      if (!node.empty() && num(row, "depth") == 0) continue;
      const auto h = str(row, "h");
      rows.emplace_back(str(row, "field"), int(num(row, "index")), h);
      if (!below.contains(h)) unseen.push_back(h);
    }
    below[node] = std::move(rows);
    for (const auto &h : unseen)
      if (!below.contains(h)) read(h);
  }

  void follow() {
    for (const auto &m : c.take("events.structure")) {
      const auto *p = params(m);
      CHECK(str(p, "sub") == sub);
      if (p->member("resync")) {
        ++resyncs;
        below.clear();
        read("");
        continue;
      }
      if (p->member("roots")) read("");
      if (const auto *parents = p->member("parents"))
        for (const auto &h : parents->array()) {
          ++named;
          // A later message says that the parent of a node that has left changed.
          if (below.contains(std::string(h.str())) && !result(c.call("scene.tree", "{" + at(std::string(h.str())) + "}"))) continue;
          read(std::string(h.str()));
        }
    }
  }

  /// The rows below every node that can be reached from the roots.
  std::map<std::string, std::vector<Row>> shown() const {
    std::map<std::string, std::vector<Row>> out;
    const auto walk = [&](const std::string &node, const auto &self) -> void {
      const auto it = below.find(node);
      if (it == below.end() || !out.emplace(node, it->second).second) return;
      for (const auto &[field, index, h] : it->second) self(h, self);
    };
    walk("", walk);
    return out;
  }
};

/// The same from one reading of the whole tree.
std::map<std::string, std::vector<Row>> whole(Client &c) {
  std::map<std::string, std::set<Row>> found{{"", {}}};
  std::vector<std::string> path;
  for (const auto *row : all(c, "scene.tree", "rows", R"("depth":1000)", 100)) {
    const auto depth = std::size_t(num(row, "depth"));
    path.resize(depth);
    const auto h = str(row, "h");
    found[depth ? path.back() : ""].emplace(str(row, "field"), int(num(row, "index")), h);
    found.try_emplace(h);
    path.push_back(h);
  }
  std::map<std::string, std::vector<Row>> out;
  for (const auto &[node, rows] : found) out[node] = {rows.begin(), rows.end()};
  return out;
}

auto sorted(std::map<std::string, std::vector<Row>> tree) {
  for (auto &[node, rows] : tree) std::ranges::sort(rows);
  return tree;
}

} // namespace

TEST_CASE("x3drc structure: the tree, ROUTEs, places and text of a scene") {
  Harness h({}, kWorldText, kTokens, {}, withYard());
  h.tick();
  Client c(h);
  REQUIRE(result(c.hello("ed")));

  std::map<std::string, std::string> handle; // by DEF name
  std::string lines;
  for (const auto *row : all(c, "scene.tree", "rows", R"("depth":9)", 2)) {
    if (!str(row, "def").empty()) handle[str(row, "def")] = str(row, "h");
    lines += std::string(std::size_t(num(row, "depth")), ' ') + str(row, "field") + ":" + std::to_string(int(num(row, "index"))) +
             " " + str(row, "type") + " " + str(row, "def") + (row->member("inline") ? " inline" : "") +
             (row->member("more") ? " more" : "") + " " + str(row, "proto") + "\n";
  }
  CHECK(lines == R"(:0 Transform Room 
 children:0 Shape Table 
  appearance:0 Appearance  
  geometry:0 Box  
 children:1 Group Shelf 
:1 Inline Yard inline 
 :0 Group  
  children:0 Transform Tree 
  children:1 Transform  
 :1 TimeSensor Wind 
:2 Transform Home Hut
 things:0 Group Bed 
:3 Group Again 
 children:0 Shape Table 
  appearance:0 Appearance  
  geometry:0 Box  
:4 TouchSensor Touch 
:5 TimeSensor Clock 
)");
  const auto top = c.call("scene.tree", R"({"depth":0})");
  CHECK(result(top)->member("rows")->at(0).member("more"));
  CHECK_FALSE(result(top)->member("rows")->at(4).member("more"));
  CHECK(result(top)->member("next")->isNull());

  std::set<std::string> routes;
  const auto end = [&](const JsonValue &e) {
    for (const auto &[def, h] : handle)
      if (h == str(&e, "h")) return def + "." + str(&e, "field");
    return std::string("?");
  };
  for (const auto *r : all(c, "scene.routes", "routes", "", 1))
    routes.insert(end(*r->member("from")) + " > " + end(*r->member("to")) + (str(r, "inline") == handle["Yard"] ? " inline" : ""));
  CHECK(routes == std::set<std::string>{"Touch.touchTime > Clock.startTime", "Touch.isActive > Home.open",
                                        "Wind.isActive > Tree.visible inline"});
  CHECK(all(c, "scene.routes", "routes", at(handle["Home"]), 10).size() == 1);

  auto d = result(c.call("scene.describe", R"({"at":"Table"})"));
  REQUIRE(d->member("placements")->array().size() == 2);
  CHECK(str(&d->member("placements")->at(0), "into") != str(&d->member("placements")->at(1), "into"));
  CHECK(num(&d->member("placements")->at(0), "index") == 0);
  d = result(c.call("scene.describe", R"({"at":"Room"})"));
  CHECK_FALSE(d->member("placements")->at(0).member("into"));
  CHECK(d->member("bounds")->member("min")->at(0).number == 9);
  CHECK(d->member("bounds")->member("max")->at(2).number == 2);
  d = result(c.call("scene.describe", R"({"at":"Home"})"));
  CHECK(str(d, "proto") == "Hut");
  const auto inside = c.call("scene.read", R"({"fields":["Home#children"]})");
  const auto body = str(&result(inside)->member("fields")->at(0).member("value")->at(0), "$ref");
  d = result(c.call("scene.describe", "{" + at(body) + "}"));
  CHECK(str(d, "body") == handle["Home"]);
  CHECK_FALSE(d->member("placements"));
  CHECK(errorCode(c.call("scene.tree", "{" + at(body) + "}")) == -32602);
  CHECK(errorCode(c.call("scene.export", "{" + at(body) + "}")) == -32602);

  for (const char *encoding : {"XML", "ClassicVRML", "JSON"}) {
    CAPTURE(encoding);
    const auto text = str(result(c.call("scene.export", std::string(R"({"encoding":")") + encoding + "\"}")), "text");
    auto again = x3d::sdk::RuntimeSession::create(x3d::sdk::parseDocument(text), withYard());
    again->tick(0);
    CHECK(again->writeScene() == h.rt->writeScene());
  }
  const auto part = str(result(c.call("scene.export", "{" + at(handle["Home"]) + "}")), "text");
  CHECK(part.find("ProtoDeclare") != std::string::npos);
  CHECK(part.find("Room") == std::string::npos);
  CHECK(errorCode(c.call("scene.export", R"({"encoding":"VRML97"})")) == -32602);
  CHECK(result(c.call("scene.tree", R"({"cursor":"0.99"})"))->member("rows")->array().empty()); // the roots were more once
  for (const char *cursor : {"x", "0/children.0", "r-1", "-1", "0.18446744073709551616"})
    CHECK_MESSAGE(errorCode(c.call("scene.tree", std::string(R"({"cursor":")") + cursor + "\"}")) == -32602, cursor);
  CHECK(errorCode(c.call("scene.routes", R"({"cursor":"q-1"})")) == -32602);
  CHECK(errorCode(c.call("scene.tree", R"({"limit":501})")) == -32602);
  CHECK(errorCode(c.call("scene.tree", R"({"at":"Room#children"})")) == -32602);
}

TEST_CASE("x3drc structure: bounds of a reused node") {
  // Tree stands in Orchard and Lone, and Orchard stands in the root nodes and in Copy.
  std::string rows;
  for (int i = 0; i < 70; ++i) rows += "<Transform translation='0 " + std::to_string(i) + " 0'><Group USE='Peg'/></Transform>";
  const std::string world = "<X3D profile='Full' version='4.1'><Scene>"
      "<Transform DEF='Orchard' translation='10 0 0'><Transform DEF='Tree' scale='2 2 2'><Shape DEF='Trunk'><Box/></Shape></Transform></Transform>"
      "<Transform DEF='Copy' translation='0 0 50'><Transform USE='Orchard'/></Transform>"
      "<Transform DEF='Lone' translation='-5 0 0'><Transform USE='Tree'/></Transform>"
      "<TransformSensor><Transform USE='Tree' containerField='targetObject'/></TransformSensor>"
      "<Group DEF='Row'><Group DEF='Peg'><Shape><Box/></Shape></Group>" + rows + "</Group></Scene></X3D>";
  Harness h({}, world.c_str(), kTokens);
  h.tick();
  Client c(h);
  REQUIRE(result(c.hello("ed")));
  const auto box = [](const JsonValue *b) {
    std::vector<double> v;
    for (const char *corner : {"min", "max"})
      for (int i = 0; i < 3; ++i) v.push_back(b->member(corner)->at(i).number);
    return v;
  };
  for (const char *name : {"Tree", "Trunk"}) {
    CAPTURE(name);
    const auto reply = c.call("scene.describe", std::string(R"({"at":")") + name + "\"}");
    const auto *d = result(reply);
    REQUIRE(d->member("boundsEach"));
    std::set<std::vector<double>> each;
    for (const auto &one : d->member("boundsEach")->array()) each.insert(box(&one));
    CHECK(each == std::set<std::vector<double>>{{8, -2, -2, 12, 2, 2}, {8, -2, 48, 12, 2, 52}, {-7, -2, -2, -3, 2, 2}});
    CHECK(d->member("boundsEach")->array().size() == 3);
    CHECK(box(d->member("bounds")) == std::vector<double>{-7, -2, -2, 12, 2, 52});
    CHECK_FALSE(d->member("moreBounds"));
  }
  const auto once = c.call("scene.describe", R"({"at":"Lone"})");
  CHECK_FALSE(result(once)->member("boundsEach"));
  CHECK(box(result(once)->member("bounds")) == std::vector<double>{-7, -2, -2, -3, 2, 2});
  const auto many = c.call("scene.describe", R"({"at":"Peg"})");
  CHECK(result(many)->member("boundsEach")->array().size() == 64);
  CHECK(result(many)->member("moreBounds"));

  // Ways up that end at no root node use up the search, and the reply says so.
  std::string ladder = "<X3D profile='Full' version='4.1'><Scene><Transform translation='7 0 0'><Group DEF='X0'><Shape><Box/></Shape></Group></Transform>"
                       "<TransformSensor><Group DEF='X4' containerField='targetObject'>";
  std::string below = "<Group USE='X0'/>";
  for (int level = 1; level < 5; ++level) {
    std::string uses;
    for (int i = 0; i < 20; ++i) {
      const auto name = "R" + std::to_string(level) + "_" + std::to_string(i);
      ladder += "<Group DEF='" + name + "'>" + below + "</Group>";
      uses += "<Group USE='" + name + "'/>";
    }
    below = uses;
  }
  ladder += "</Group></TransformSensor><Transform translation='9 0 0'><Group USE='X0'/></Transform></Scene></X3D>";
  Harness deep({}, ladder.c_str(), kTokens);
  deep.tick();
  Client d(deep);
  REQUIRE(result(d.hello("ed")));
  const auto cut = d.call("scene.describe", R"({"at":"X0"})");
  REQUIRE(result(cut)->member("bounds"));
  CHECK(result(cut)->member("moreBounds"));
}

TEST_CASE("x3drc structure: describing a node with thousands of parents") {
  std::string rows = "<Group><Group DEF='Peg'><Shape><Box/></Shape></Group></Group>";
  for (int i = 1; i < 20'000; ++i) rows += "<Group><Group USE='Peg'/></Group>";
  // Three levels of 150 nodes, each with all of the level below.
  const auto net = [](const std::function<std::string(int)> &bottom) {
    std::string levels, below;
    for (int level = 0; level < 3; ++level) {
      std::string uses;
      for (int i = 0; i < 150; ++i) {
        const auto name = "L" + std::to_string(level) + "_" + std::to_string(i);
        levels += "<Group DEF='" + name + "'>" + (level ? below : bottom(i)) + "</Group>";
        uses += "<Group USE='" + name + "'/>";
      }
      below = uses;
    }
    return levels;
  };
  const auto pinned = net([](int i) { return std::string(i ? "<Shape USE='Pin'/>" : "<Shape DEF='Pin'><Box/></Shape>"); });
  const auto given = net([](int i) {
    return "<ProtoInstance name='Holder'><fieldValue name='kids'>" +
        std::string(i ? "<Shape USE='Pin'/>" : "<Shape DEF='Pin'><Box/></Shape>") + "</fieldValue></ProtoInstance>";
  });
  const std::string world = "<X3D profile='Full' version='4.0'><Scene>"
      "<ProtoDeclare name='Holder'><ProtoInterface><field name='kids' type='MFNode' accessType='inputOutput'/></ProtoInterface>"
      "<ProtoBody><Group><IS><connect nodeField='children' protoField='kids'/></IS></Group></ProtoBody></ProtoDeclare>"
      "<ProtoDeclare name='Net'><ProtoBody><Group>" + pinned + "</Group></ProtoBody></ProtoDeclare>"
      "<ProtoDeclare name='Given'><ProtoBody><Group>" + given + "</Group></ProtoBody></ProtoDeclare>"
      "<Group DEF='Row'>" + rows + "</Group><ProtoInstance name='Net' DEF='Home'/><ProtoInstance name='Given' DEF='Away'/>"
      "<StaticGroup>" + pinned + "</StaticGroup></Scene></X3D>";
  const auto load = std::chrono::steady_clock::now();
  Harness h({}, world.c_str(), kTokens);
  h.tick();
  const auto child = [](const X3DNode &node) {
    const auto *group = dynamic_cast<const x3d::nodes::X3DGroupingNode *>(&node);
    REQUIRE(group);
    return group->getChildren().front();
  };
  const auto &scene = h.rt->scene();
  const auto start = std::chrono::steady_clock::now();
  const auto loaded = start - load;
  const auto pegs = h.rt->authored().placeOf(scene.resolve("Peg"));
  const auto boxes = h.rt->authored().worldBoxes(*scene.resolve("Peg"), 64);
  const auto inNet = h.rt->authored().placeOf(child(*child(*scene.resolve("Home"))));
  const auto inGiven = h.rt->authored().placeOf(child(*child(*child(*scene.resolve("Away")))));
  const auto still = h.rt->authored().placeOf(scene.resolve("Pin")); // in the StaticGroup
  const auto took = std::chrono::steady_clock::now() - start;
  CHECK(pegs.slots.size() == 20'000);
  CHECK(boxes.boxes.size() == 64);
  CHECK(boxes.more);
  CHECK(inNet.slots.empty());
  CHECK(inNet.instance == scene.resolve("Home"));
  CHECK(inGiven.slots.empty());
  CHECK(inGiven.instance == scene.resolve("Away"));
  CHECK_FALSE(still.instance);
  MESSAGE("described in " << std::chrono::duration<double>(took).count() << " s, loaded in "
                          << std::chrono::duration<double>(loaded).count() << " s");
  // Both grow with the size of the scene, and a slow machine slows both.
  CHECK(took < 2 * loaded);
}

TEST_CASE("x3drc structure: a body node that its own Script names is still in the body") {
  // The body of Out has the instance of Inner beside its first node, and the
  // Script of Inner holds the first node of Inner.
  Harness h({}, "<X3D profile='Full' version='4.0'><Scene>"
                "<ProtoDeclare name='Inner'><ProtoBody><Group DEF='First'/><Script><field name='up' type='SFNode' accessType='initializeOnly'>"
                "<Group USE='First'/></field></Script></ProtoBody></ProtoDeclare>"
                "<ProtoDeclare name='Outer'><ProtoBody><Transform/><ProtoInstance name='Inner'/></ProtoBody></ProtoDeclare>"
                "<ProtoInstance name='Outer' DEF='Out'/></Scene></X3D>", kTokens);
  h.tick();
  const auto &scene = h.rt->scene();
  int found = 0;
  for (const auto &placement : scene.protoPeerPlacements) {
    const auto peer = placement.peer.lock();
    REQUIRE(peer);
    CAPTURE(peer->nodeTypeName());
    CHECK(h.rt->authored().bodyOf(peer.get()) == scene.resolve("Out").get());
    ++found;
  }
  CHECK(found == 2);
}

TEST_CASE("x3drc structure: a node of a StaticGroup in a PROTO body is in the body") {
  Harness h({}, "<X3D profile='Full' version='4.0'><Scene>"
                "<ProtoDeclare name='P'><ProtoBody><Group><StaticGroup><Group/></StaticGroup></Group></ProtoBody></ProtoDeclare>"
                "<ProtoInstance name='P' DEF='Out'/><StaticGroup><Group DEF='Still'/></StaticGroup></Scene></X3D>", kTokens);
  h.tick();
  const auto out = h.rt->scene().resolve("Out");
  const auto &still = dynamic_cast<const x3d::nodes::X3DGroupingNode &>(*out).getChildren().front();
  const auto child = dynamic_cast<const x3d::nodes::StaticGroup &>(*still).getChildren().front();
  auto authored = h.rt->authored();
  CHECK(authored.placeOf(child).instance == out);
  const auto place = authored.placeOf(h.rt->scene().resolve("Still"));
  CHECK_FALSE(place.instance);
  CHECK(place.slots.empty());
}

TEST_CASE("x3drc structure: the boxes of a node behind thousands of others") {
  std::string rows;
  for (int i = 0; i < 40'000; ++i) rows += "<Group/>";
  for (int i = 0; i < 60; ++i) rows += "<Transform>" + std::string(i ? "<Shape USE='Pin'/>" : "<Shape DEF='Pin'><Box/></Shape>") + "</Transform>";
  const auto world = "<X3D profile='Full' version='4.0'><Scene><Group>" + rows + "</Group></Scene></X3D>";
  Harness h({}, world.c_str(), kTokens);
  h.tick();
  const auto found = h.rt->authored().worldBoxes(*h.rt->scene().resolve("Pin"), 64);
  CHECK(found.boxes.size() == 60);
  CHECK_FALSE(found.more);
}

TEST_CASE("x3drc structure: only editors see it") {
  Harness h({}, kWorldText, kTokens, {}, withYard());
  h.tick();
  for (const char *token : {"obs", "op"}) {
    CAPTURE(token);
    Client c(h);
    REQUIRE(result(c.hello(token)));
    for (const char *method : {"scene.tree", "scene.routes", "scene.export"}) CHECK(errorKind(c.call(method)) == "denied");
    CHECK(errorKind(c.call("events.subscribe", R"({"structure":true})")) == "denied");
    const auto d = c.call("scene.describe", R"({"at":"Room"})");
    REQUIRE(result(d));
    for (const char *extra : {"placements", "bounds", "boundsEach", "proto", "body"}) CHECK_FALSE(result(d)->member(extra));
  }
  // Text is scene content, which a session can go without.
  Client c(h);
  REQUIRE(result(c.hello("ed", R"(,"want":["events.subscribe"])")));
  CHECK(result(c.call("scene.tree")));
  CHECK(errorKind(c.call("scene.export")) == "denied");
}

TEST_CASE("x3drc structure: replies stay within one message") {
  rc::Limits limits;
  limits.maxMessageBytes = 2000;
  std::string scene = "<X3D profile='Full' version='4.0'><Scene>";
  for (int i = 0; i < 100; ++i) {
    const auto n = "Clock" + std::to_string(i);
    scene += "<TimeSensor DEF='" + n + "'/><ROUTE fromNode='" + n + "' fromField='isActive' toNode='" + n + "' toField='loop'/>";
  }
  Harness h(limits, (scene + "</Scene></X3D>").c_str(), kTokens);
  Client c(h);
  REQUIRE(result(c.hello("ed")));
  for (const char *method : {"scene.tree", "scene.routes"}) {
    std::string wire;
    c.ch->receive(std::string(R"({"jsonrpc":"2.0","id":1,"method":")") + method + R"(","params":{"limit":100}})");
    h.server->service();
    REQUIRE(c.ch->popOutgoing(wire));
    CHECK(wire.size() <= limits.maxMessageBytes);
    CHECK(wire.size() > limits.maxMessageBytes / 2);
  }
  CHECK(all(c, "scene.tree", "rows", "", 100).size() == 100);
  CHECK(all(c, "scene.routes", "routes", "", 100).size() == 100);
  CHECK(errorKind(c.call("scene.export")) == "resource_limit");
  CHECK(result(c.call("scene.export", R"({"at":"Clock7"})")));
}

TEST_CASE("x3drc structure: a changed parent, the roots and ROUTEs are announced, before values") {
  Harness h({}, kWorldText, kTokens, {}, withYard());
  h.tick();
  Client c(h), late(h);
  REQUIRE(result(c.hello("ed")));
  REQUIRE(result(late.hello("ed")));
  CHECK(errorCode(c.call("events.subscribe", R"({"structure":true,"select":[{"at":"Room#translation"}]})")) == -32602);
  const auto sub = str(result(c.call("events.subscribe", R"({"structure":true})")), "subscription");
  REQUIRE(result(late.call("events.subscribe", R"({"structure":true})")));
  REQUIRE(result(c.call("events.subscribe", R"({"select":[{"at":"Room#children"}]})")));
  const auto room = str(&result(c.call("scene.query", R"({"name":"Room"})"))->member("nodes")->at(0), "h");
  auto &rt = *h.rt;
  X3DNode *node = rt.scene().resolve("Room").get();
  h.tick();
  CHECK(c.take("events.structure").empty());

  rt.insertNode(node, "children", 0, rt.createNodes("<Transform/>")[0]);
  h.tick();
  c.drain();
  REQUIRE(c.inbox.size() == 2);
  CHECK(c.inbox[0]->member("method")->str() == "events.structure");
  CHECK(c.inbox[1]->member("method")->str() == "events.frame");
  const auto *p = params(c.inbox[0]);
  REQUIRE(p->member("parents"));
  CHECK(p->member("parents")->array().size() == 1);
  CHECK(p->member("parents")->at(0).str() == room);
  CHECK_FALSE(p->member("roots"));
  CHECK_FALSE(p->member("routes"));
  c.inbox.clear();
  CHECK(late.take("events.structure").empty()); // it was never given a node of the list

  rt.insertNode(nullptr, "", 0, rt.createNodes("<Transform/>")[0]);
  rt.addRoute(rt.scene().resolve("Clock").get(), "isActive", node, "visible");
  h.tick();
  for (Client *each : {&c, &late}) {
    const auto got = each->take("events.structure");
    REQUIRE(got.size() == 1);
    CHECK(params(got[0])->member("roots"));
    CHECK(params(got[0])->member("routes"));
    CHECK_FALSE(params(got[0])->member("parents"));
  }
  rt.addRoute(rt.scene().resolve("Clock").get(), "isActive", node, "visible"); // it is there already
  h.tick();
  CHECK(c.take("events.structure").empty());

  REQUIRE(result(c.call("events.unsubscribe", R"({"subscription":")" + sub + "\"}")));
  rt.removeNode(nullptr, "", 0);
  h.tick();
  CHECK(c.take("events.structure").empty());
  CHECK(late.take("events.structure").size() == 1);
}

TEST_CASE("x3drc structure: a client's tree follows random edits, a slow client included") {
  int named = 0, resyncs = 0;
  for (unsigned seed = 1; seed <= 12; ++seed) {
    CAPTURE(seed);
    std::mt19937 random(seed);
    const auto below = [&](std::size_t n) { return random() % n; };
    rc::Limits limits;
    limits.softOutgoingBytes = 600;
    Harness h(limits, kWorldText, kTokens, {}, withYard());
    h.tick();
    auto &rt = *h.rt;
    Client c(h);
    REQUIRE(result(c.hello("ed")));
    Mirror mirror(c);
    std::vector<std::shared_ptr<X3DNode>> lists; // nodes with children to edit
    for (const char *name : {"Room", "Shelf", "Bed", "Again"}) lists.push_back(rt.scene().resolve(name));
    std::vector<std::shared_ptr<X3DNode>> loose;
    for (int step = 0; step < 30; ++step) {
      CAPTURE(step);
      for (std::size_t edits = 1 + below(4); edits; --edits) {
        X3DNode *parent = below(4) ? lists[below(lists.size())].get() : nullptr;
        if (parent && !rt.context().sceneNodes().contains(parent)) parent = nullptr;
        const char *field = parent ? "children" : "";
        const auto count = parent ? rt.childNodes(parent, field).size() : rt.scene().rootNodes.size();
        try {
          if (count && below(5) < 2) {
            const auto gone = rt.removeNode(parent, field, below(count));
            if (below(2)) loose.push_back(gone);
          } else {
            static const char *const texts[] = {
                "<Group><Transform/><Shape><Box/></Shape></Group>", "<Transform><Transform/></Transform>",
                "<ProtoDeclare name='Box'><ProtoInterface><field name='held' type='MFNode' accessType='inputOutput'/></ProtoInterface>"
                "<ProtoBody><Group><IS><connect nodeField='children' protoField='held'/></IS></Group><TimeSensor/></ProtoBody></ProtoDeclare>"
                "<ProtoInstance name='Box'><fieldValue name='held'><Transform/></fieldValue></ProtoInstance>",
                "<Inline url='\"yard.x3d\"'/>"};
            auto node = !loose.empty() && below(3) == 0 ? loose[below(loose.size())] : rt.createNodes(texts[below(4)])[0];
            rt.insertNode(parent, field, below(count + 1), node);
            if (node->nodeTypeName() == "Group" || node->nodeTypeName() == "Transform") lists.push_back(node);
          }
        } catch (const x3d::runtime::SceneEditError &) { // there already, or a cycle
        }
      }
      if (below(3) == 0) loose.clear();
      h.tick();
      if (below(12) == 0) rt.context().markSceneTopologyChanged(); // a change nobody can name
      if (below(3)) continue;                // the client reads nothing for a while
      h.tick();
      mirror.follow();
      h.tick(); // what the full queue left out
      mirror.follow();
      CHECK(sorted(mirror.shown()) == whole(c));
    }
    named += mirror.named;
    resyncs += mirror.resyncs;
  }
  CHECK(named > 100);
  MESSAGE(named << " named parents, " << resyncs << " times everything");
}

TEST_CASE("x3drc structure: the handles of nodes that are gone are not kept") {
  Harness h({}, kWorldText, kTokens, {}, withYard());
  Client c(h);
  REQUIRE(result(c.hello("ed")));
  auto &rt = *h.rt;
  std::string first;
  std::uint64_t last = 0;
  for (int i = 0; i < 30; ++i) {
    std::string many = "<Group>";
    for (int k = 0; k < 200; ++k) many += "<Transform/>";
    rt.insertNode(nullptr, "", 0, rt.createNodes(many + "</Group>")[0]);
    const auto rows = all(c, "scene.tree", "rows", R"("depth":1)", 300);
    if (first.empty()) first = str(rows[1], "h");
    last = std::stoull(str(rows[200], "h").substr(2));
    rt.removeNode(nullptr, "", 0);
  }
  CHECK(last > 6000);
  CHECK(errorKind(c.call("scene.describe", "{" + at(first) + "}")) == "stale_handle");
  for (const char *never : {"n-0", "n-01", "n-99999999", "n-99999999999999999999999"})
    CHECK(errorKind(c.call("scene.describe", "{" + at(never) + "}")) != "stale_handle");
}
