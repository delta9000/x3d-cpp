// view.render and pointer.click: rights, views, what a press meets, and the
// ticks a click takes.
#include "harness.hpp"

#include "doctest/doctest.h"

#include <atomic>
#include <string>

using namespace x3drc_test;

namespace {

const char *kWorld = R"(<X3D profile='Immersive' version='4.0'><Scene>
  <Viewpoint DEF='Front' description='The front' position='0 0 10'/>
  <Viewpoint DEF='Back' position='0 0 -10' orientation='0 1 0 3.14159'/>
  <Transform translation='-2 0 0'><TouchSensor DEF='Button'/><Shape DEF='Pad'><Box size='1 1 1'/></Shape></Transform>
  <Transform translation='2 0 0'><PlaneSensor DEF='Slider'/><Transform DEF='Knob'><Shape><Box size='1 1 1'/></Shape></Transform></Transform>
  <Transform DEF='Wall' translation='0 0 1'><Shape><Box size='1 1 1'/></Shape></Transform>
  <Transform translation='0 0 -3'><TouchSensor DEF='Hidden'/><Shape><Box size='.2 .2 .2'/></Shape></Transform>
  <ROUTE fromNode='Slider' fromField='translation_changed' toNode='Knob' toField='translation'/>
</Scene></X3D>)";

const char *kRoles = R"({"tokens": {"obs": "observer", "op": "operator", "ed": "editor"}, "pointer": "operator",
  "expose": [{"at": "Button", "fields": ["*"]}]})";

x3d::sdk::SessionOptions pointing() {
  x3d::sdk::SessionOptions options;
  options.interaction.pointingSensors = true;
  options.interaction.anchors = true;
  return options;
}

/// A harness whose server draws: it answers with a "file" that names the size.
struct ViewWorld : Harness {
  int drawn = 0;
  explicit ViewWorld(const char *policy = kRoles, x3d::x3drc::Limits limits = {}, std::size_t bytes = 5)
      : Harness(limits, kWorld, policy, {}, pointing()) {
    x3d::x3drc::ServerOptions o;
    o.policy = x3d::x3drc::Policy::parse(policy);
    o.limits = limits;
    o.picture = [this, bytes](x3d::runtime::RuntimeSession &, const x3d::runtime::SessionView &view, int w, int h) {
      ++drawn;
      x3d::x3drc::PictureReply reply;
      reply.png = std::string(bytes, 'x');
      reply.shapes = static_cast<std::size_t>(w);
      reply.inView = static_cast<std::size_t>(h);
      reply.coverage = view.viewpoint ? 0.5 : 0;
      if (!view.viewpoint) reply.empty = {"nothing there"};
      return reply;
    };
    server = std::make_unique<x3d::x3drc::Server>(*rt, o);
    tick();
  }
};

std::string errorMessage(const Msg &m) { return str(error(m), "message"); }

/// Whether the pointer's button is down on the sensor.
bool held(Client &c, const std::string &sensor) {
  const auto read = c.call("scene.read", R"({"fields":[")" + sensor + "#isActive\"]}");
  return result(read)->member("fields")->array()[0].member("value")->boolean;
}

Msg finalStatus(ViewWorld &h, Client &c, const std::string &params) {
  const Msg accepted = c.call("pointer.click", params);
  REQUIRE_MESSAGE(result(accepted), errorMessage(accepted));
  for (int i = 0; i < 40; ++i) {
    h.tick();
    c.drain();
    for (const Msg &m : c.inbox)
      if (const auto *p = m->member("params"); p && p->member("state") && p->member("state")->str() != "submitted") {
        const Msg found(m, p);
        c.inbox.clear();
        return found;
      }
  }
  FAIL("the click never ended");
  return nullptr;
}

} // namespace

TEST_CASE("view.render answers with a picture of the view asked for") {
  ViewWorld h;
  Client ed(h);
  ed.hello("ed");
  const auto plain = ed.call("view.render");
  REQUIRE(result(plain));
  CHECK(result(plain)->member("png")->str() == "eHh4eHg=");
  CHECK(result(plain)->member("shapes")->number == 640);
  CHECK(result(plain)->member("inView")->number == 480);
  CHECK(result(plain)->member("viewpoint"));
  const auto eye = ed.call("view.render", R"({"view":{"from":[0,5,5],"to":[0,0,0]},"width":100,"height":50})");
  REQUIRE(result(eye));
  CHECK(result(eye)->member("empty")->array()[0].str() == "nothing there");
  CHECK_FALSE(result(eye)->member("viewpoint"));
  CHECK(result(ed.call("view.render", R"({"view":{"viewpoint":"2"}})")));
  CHECK(result(ed.call("view.render", R"({"view":{"frame":"Knob"}})")));
  CHECK(result(ed.call("view.render", R"({"view":{"whole":true}})")));

  const int before = h.drawn;
  for (const char *bad : {R"({"width":0})", R"({"height":5000})", R"({"view":{"from":[0,1]}})", R"({"view":{"to":[0,0,0]}})",
                          R"({"view":{"frame":"Pad","viewpoint":"Front"}})", R"({"view":{"zoom":2}})", R"({"size":3})"})
    CHECK_MESSAGE(errorCode(ed.call("view.render", bad)) == -32602, bad);
  CHECK(errorKind(ed.call("view.render", R"({"view":{"frame":"Nobody"}})")) == "not_found");
  CHECK(errorMessage(ed.call("view.render", R"({"view":{"viewpoint":"Side"}})")).find("1 Front 'The front', 2 Back") != std::string::npos);
  CHECK(h.drawn == before);
}

TEST_CASE("Who gets pictures and who may click is up to the policy") {
  ViewWorld h;
  Client op(h), obs(h);
  op.hello("op");
  obs.hello("obs");
  CHECK(errorKind(op.call("view.render")) == "denied");
  CHECK(errorKind(obs.call("pointer.click", R"({"at":"Button"})")) == "denied");
  CHECK(finalStatus(h, op, R"({"at":"Button"})")->member("state")->str() == "processed");
  // What the operator cannot see has no name for it, in an address or a reason.
  CHECK(errorKind(op.call("pointer.click", R"({"at":"Slider"})")) == "not_found");
  CHECK(errorMessage(op.call("pointer.click", R"({"at":"Button","view":{"viewpoint":"Side"}})")).find("Front") == std::string::npos);

  ViewWorld open(R"({"tokens": {"obs": "observer"}, "picture": "observer"})");
  Client viewer(open);
  viewer.hello("obs");
  CHECK(result(viewer.call("view.render")));
  CHECK_THROWS(x3d::x3drc::Policy::parse(R"({"pointer": "observer"})"));

  Harness plain(x3d::x3drc::Limits{}, kWorld, kRoles); // no picture, no pointing
  Client ed(plain);
  ed.hello("ed");
  CHECK(errorMessage(ed.call("view.render")) == "this server draws no pictures");
  CHECK(errorMessage(ed.call("pointer.click", R"({"at":"Button"})")) == "this world takes no pointer");
}

TEST_CASE("A picture that does not fit in a message is refused") {
  x3d::x3drc::Limits limits;
  limits.maxMessageBytes = 4096;
  ViewWorld h(kRoles, limits, 4000);
  Client ed(h);
  ed.hello("ed");
  CHECK(errorKind(ed.call("view.render")) == "resource_limit");
}

TEST_CASE("pointer.click presses in one tick and releases in the next") {
  ViewWorld h;
  Client ed(h);
  ed.hello("ed");
  REQUIRE(result(ed.call("events.subscribe", R"({"select":[{"at":"Button#isActive"},{"at":"Button#touchTime"}],"policy":"every"})")));
  const auto status = finalStatus(h, ed, R"({"at":"Button"})");
  CHECK(status->member("state")->str() == "processed");
  CHECK(status->member("tick")->number == status->member("pressTick")->number + 1);
  const auto *click = status->member("click");
  REQUIRE(click);
  CHECK(click->member("hit")->boolean);
  REQUIRE(click->member("sensors")->array().size() == 1);
  CHECK(click->member("sensors")->array()[0].member("def")->str() == "Button");
  CHECK_FALSE(held(ed, "Button"));

  // The same place by position, and a miss.
  const auto &at = click->member("at")->array();
  const std::string xy = "{\"x\":" + std::to_string(at[0].number) + ",\"y\":" + std::to_string(at[1].number) + "}";
  CHECK(finalStatus(h, ed, xy)->member("click")->member("sensors")->array().size() == 1);
  CHECK_FALSE(finalStatus(h, ed, R"({"x":0.01,"y":0.01})")->member("click")->member("hit")->boolean);
}

TEST_CASE("A drag moves a slider before the release") {
  ViewWorld h;
  Client ed(h);
  ed.hello("ed");
  const auto status = finalStatus(h, ed, R"({"at":"Slider","to":[0.9,0.5]})");
  CHECK(status->member("state")->str() == "processed");
  CHECK(status->member("tick")->number > status->member("pressTick")->number + 5);
  const auto moved = ed.call("scene.read", R"({"fields":["Knob#translation"]})");
  CHECK(result(moved)->member("fields")->array()[0].member("value")->array()[0].number > 0.5);
}

TEST_CASE("A click that cannot reach its node says why, and changes nothing") {
  ViewWorld h;
  Client ed(h);
  ed.hello("ed");
  const auto covered = finalStatus(h, ed, R"({"at":"Hidden"})");
  CHECK(covered->member("state")->str() == "failed");
  CHECK(covered->member("effects")->str() == "none");
  CHECK(covered->member("error")->member("message")->str() == "Hidden is covered by Wall in this view");
  CHECK(covered->member("error")->member("data")->member("kind")->str() == "not_clickable");
  CHECK(covered->member("error")->member("data")->member("blocker"));
  const auto away = finalStatus(h, ed, R"({"at":"Button","view":{"from":[0,0,10],"to":[0,0,20]}})");
  CHECK(away->member("error")->member("message")->str() == "Button is outside this view; give view to look from elsewhere");
  CHECK(finalStatus(h, ed, R"({"at":"Hidden","view":{"viewpoint":"Back"}})")->member("state")->str() == "processed");
  for (const char *bad : {"{}", R"({"x":1})", R"({"x":2,"y":0})", R"({"at":"Button","x":0,"y":0})", R"({"at":"Button#touchTime"})",
                          R"({"at":"Button","to":[1]})", R"({"at":"Button","button":2})"})
    CHECK_MESSAGE(errorCode(ed.call("pointer.click", bad)) == -32602, bad);
}

TEST_CASE("Writes wait for a click to end, and a client that leaves does not hold the button") {
  ViewWorld h;
  Client ed(h), other(h);
  ed.hello("ed");
  other.hello("ed");
  REQUIRE(result(ed.call("pointer.click", R"({"at":"Slider","to":[0.8,0.5]})")));
  REQUIRE(result(other.call("update.submit", R"({"ops":[{"op":"set","at":"Wall#translation","value":[0,3,0]}]})")));
  h.tick();
  CHECK(held(other, "Slider"));
  ed.ch->closedByPeer();
  for (int i = 0; i < 12; ++i) h.tick();
  CHECK_FALSE(held(other, "Slider"));
  h.tick();
  other.drain();
  bool processed = false;
  for (const auto &m : other.inbox)
    if (const auto *p = m->member("params"); p && p->member("state")) processed |= p->member("state")->str() == "processed";
  CHECK(processed);
}

TEST_CASE("The user's pointer and a click do not get into each other's way") {
  using namespace x3d::runtime;
  for (const bool perLayer : {false, true}) {
    CAPTURE(perLayer);
    ViewWorld h;
    Client ed(h);
    ed.hello("ed");
    auto &ctx = h.rt->context();
    // What x3d_session_set_pointer does, called in each frame.
    const auto user = [&](float x, float y, bool down) {
      const auto to = pointerAt(*h.rt, sessionView(*h.rt), x, y, 640, 480);
      if (perLayer) ctx.setPointerLayerRays(to.rays);
      ctx.setPointerScreen(to.screenX, to.screenY);
      ctx.setPointer(to.ray);
      ctx.setPointerModifiers(0);
      ctx.setPointerPresent(true);
      ctx.setPointerButton(down);
    };
    const auto frames = [&](int n, float x, float y, bool down) {
      for (int i = 0; i < n; ++i) user(x, y, down), h.tick();
    };
    const auto place = [&](const char *node) {
      const auto aim = aimAtNode(*h.rt, sessionView(*h.rt), h.rt->scene().resolve(node).get(), 640, 480);
      REQUIRE(aim.problem == PointerAim::Problem::None);
      return std::pair{aim.bearing.x, aim.bearing.y};
    };
    int touches = 0;
    const auto count = [&] {
      for (const auto &m : ed.take("events.frame"))
        touches += static_cast<int>(params(m)->member("changes")->array().size());
      return std::exchange(touches, 0);
    };
    const auto clicked = [&](const std::string &click) {
      REQUIRE(result(ed.call("pointer.click", click)));
      frames(14, 0.01f, 0.01f, false);
      const auto statuses = ed.take("update.status");
      REQUIRE_FALSE(statuses.empty());
      return str(params(statuses.back()), "state");
    };
    REQUIRE(result(ed.call("events.subscribe", R"({"select":[{"at":"Button#touchTime"}],"policy":"every"})")));
    frames(2, 0.01f, 0.01f, false);

    CHECK(clicked(R"({"at":"Button"})") == "processed");
    CHECK(count() == 1);
    CHECK(clicked(R"({"at":"Button","to":[0.31,0.51]})") == "processed");
    CHECK(count() == 1);
    CHECK(ctx.pointerState().edges.empty());
    CHECK(clicked(R"({"at":"Slider","to":[0.8,0.5]})") == "processed");
    const auto knob = ed.call("scene.read", R"({"fields":["Knob#translation"]})");
    CHECK(std::abs(result(knob)->member("fields")->array()[0].member("value")->array()[0].number) < 10);

    // The user's own press afterwards goes where the user points.
    count();
    const auto [x, y] = place("Button");
    frames(1, 0.01f, 0.9f, true);
    frames(2, 0.01f, 0.9f, false);
    CHECK(count() == 0);
    frames(1, x, y, true);
    frames(2, x, y, false);
    CHECK(count() == 1);

    // While the user holds the button a click is refused.
    frames(1, x, y, true);
    REQUIRE(result(ed.call("pointer.click", R"({"at":"Slider"})")));
    frames(2, x, y, true);
    CHECK(held(ed, "Button"));
    const auto refused = ed.take("update.status");
    CHECK(str(params(refused.back()), "state") == "failed");
    frames(2, x, y, false);
    CHECK(count() == 1);
  }
}

TEST_CASE("A click lets go when the server ends") {
  ViewWorld h;
  Client ed(h);
  ed.hello("ed");
  REQUIRE(result(ed.call("pointer.click", R"({"at":"Slider","to":[0.8,0.5]})")));
  h.tick(), h.tick();
  CHECK(held(ed, "Slider"));
  const auto knob = [](Client &c) {
    const auto read = c.call("scene.read", R"({"fields":["Knob#translation"]})");
    return result(read)->member("fields")->array()[0].member("value")->array()[1].number;
  };
  const double before = knob(ed);
  // The user presses elsewhere meanwhile, and holds.
  x3d::runtime::setPointer(h.rt->context(), x3d::runtime::pointerAt(*h.rt, x3d::runtime::sessionView(*h.rt), 0.1f, 0.1f, 640, 480));
  h.rt->context().setPointerButton(true);
  h.server.reset();
  for (int i = 0; i < 3; ++i) h.rt->tick(h.now += 0.01);
  x3d::x3drc::ServerOptions o;
  o.policy = x3d::x3drc::Policy::parse(kRoles);
  h.server = std::make_unique<x3d::x3drc::Server>(*h.rt, o);
  Client again(h);
  again.hello("ed");
  CHECK_FALSE(held(again, "Slider"));
  CHECK(knob(again) == doctest::Approx(before));
}

TEST_CASE("A click after a cancelled drag waits until the drag has let go") {
  ViewWorld h;
  std::atomic<bool> stop{false};
  auto options = pointing();
  options.budget.cancel = &stop;
  h.server.reset();
  h.rt = x3d::sdk::RuntimeSession::create(x3d::sdk::parseDocument(kWorld, x3d::sdk::Encoding::XML), options);
  x3d::x3drc::ServerOptions o;
  o.policy = x3d::x3drc::Policy::parse(kRoles);
  h.server = std::make_unique<x3d::x3drc::Server>(*h.rt, o);
  h.tick();
  Client ed(h);
  ed.hello("ed");
  REQUIRE(result(ed.call("pointer.click", R"({"at":"Slider","to":[0.8,0.5]})")));
  REQUIRE(result(ed.call("pointer.click", R"({"at":"Button"})")));
  h.tick(), h.tick(), h.tick();
  REQUIRE(held(ed, "Slider"));
  stop = true;
  CHECK_THROWS_AS(h.tick(), x3d::OperationCancelled);
  stop = false;
  h.rt->context().borrowPointer({}); // a second return does not skip the release
  h.tick();
  CHECK_FALSE(held(ed, "Slider"));
  CHECK_FALSE(held(ed, "Button"));
  h.tick();
  CHECK_FALSE(held(ed, "Slider"));
  CHECK(held(ed, "Button"));
  h.tick();
  CHECK_FALSE(held(ed, "Button"));
}

TEST_CASE("A fault that a click causes belongs to the click") {
  ViewWorld h;
  x3d::sdk::SessionOptions options = pointing();
  options.anchorActivationHandler = [](const auto &) { throw std::runtime_error("the handler failed"); };
  h.server.reset();
  h.rt = x3d::sdk::RuntimeSession::create(
      x3d::sdk::parseDocument("<X3D profile='Immersive' version='4.0'><Scene><Anchor DEF='A' url='\"x.html\"'><Shape><Box/></Shape></Anchor></Scene></X3D>",
                              x3d::sdk::Encoding::XML), options);
  x3d::x3drc::ServerOptions o;
  o.policy = x3d::x3drc::Policy::parse(R"({"tokens": {"ed": "editor"}})");
  h.server = std::make_unique<x3d::x3drc::Server>(*h.rt, o);
  h.tick();
  Client ed(h);
  ed.hello("ed");
  REQUIRE(result(ed.call("pointer.click", R"({"at":"A"})")));
  for (int i = 0; i < 3 && !h.server->faulted(); ++i) CHECK_NOTHROW(h.tick());
  CHECK(h.server->faultReason().starts_with("submission u-"));
  const auto statuses = ed.take("update.status");
  REQUIRE_FALSE(statuses.empty());
  CHECK(str(params(statuses.back()), "state") == "failed");
}

TEST_CASE("A role gets no names that it cannot see from views and warnings") {
  ViewWorld h;
  Client op(h);
  op.hello("op");
  std::string first;
  for (const char *name : {"Front", "The front", "1", "Nope"}) {
    const auto answer = op.call("pointer.click", std::string(R"({"at":"Button","view":{"viewpoint":")") + name + "\"}}");
    CHECK(errorKind(answer) == "not_found");
    if (first.empty()) first = errorMessage(answer);
    CHECK(errorMessage(answer) == first);
  }
  x3d::x3drc::ServerOptions o;
  o.policy = x3d::x3drc::Policy::parse(R"({"tokens": {"obs": "observer", "ed": "editor"}, "picture": "observer"})");
  o.picture = [](x3d::runtime::RuntimeSession &, const x3d::runtime::SessionView &, int, int) {
    x3d::x3drc::PictureReply reply;
    reply.png = "x";
    reply.warnings = {"texture not loaded: private/plan.png"};
    return reply;
  };
  h.server = std::make_unique<x3d::x3drc::Server>(*h.rt, o);
  Client obs(h), ed(h);
  obs.hello("obs");
  ed.hello("ed");
  CHECK(result(obs.call("view.render"))->member("warnings")->array()[0].str() == "1 warning, for the editor role to read");
  CHECK(result(ed.call("view.render"))->member("warnings")->array()[0].str() == "texture not loaded: private/plan.png");
}

TEST_CASE("Many wrong addresses in one message share one search for names") {
  std::string scene = "<X3D profile='Immersive' version='4.0'><Scene>";
  for (int i = 0; i < 5000; ++i) scene += "<Group DEF='AGroupWithALongName" + std::to_string(i) + "'/>";
  Harness h({}, (scene + "</Scene></X3D>").c_str(), R"({"tokens": {"obs": "observer", "ed": "editor"}})");
  Client ed(h);
  ed.hello("ed");
  std::string fields;
  for (int i = 0; i < 500; ++i) fields += std::string(i ? "," : "") + "\"BGroupWithALongName" + std::to_string(i) + "#children\"";
  const auto start = std::chrono::steady_clock::now();
  REQUIRE(result(ed.call("scene.read", "{\"fields\":[" + fields + "]}")));
  // One search a field would compare 2.5 million names, many seconds in a debug build.
  CHECK(std::chrono::steady_clock::now() - start < std::chrono::seconds(2));
}

TEST_CASE("Handles are never given twice while the world runs") {
  ViewWorld h;
  std::string first;
  {
    Client a(h);
    a.hello("ed");
    first = std::string(result(a.call("scene.describe", R"({"at":"Pad"})"))->member("h")->str());
    a.ch->closedByPeer();
    h.tick();
  }
  Client b(h);
  b.hello("ed");
  CHECK(errorKind(b.call("scene.describe", "{\"at\":\"$" + first + "\"}")) == "stale_handle");
  CHECK(result(b.call("scene.describe", R"({"at":"Wall"})"))->member("h")->str() != first);
}

TEST_CASE("Addresses that find nothing suggest what was meant") {
  ViewWorld h;
  Client ed(h);
  ed.hello("ed");
  const auto text = [&](const char *at) { return errorMessage(ed.call("scene.describe", std::string("{\"at\":\"") + at + "\"}")); };
  CHECK(text("button") == "no node at button; did you mean Button? scene.query lists the nodes");
  CHECK(text("Slidr") == "no node at Slidr; did you mean Slider? scene.query lists the nodes");
  CHECK(text("Elephant") == "no node at Elephant; scene.query lists the nodes");
  CHECK(text("n-1") == "no node at n-1; write $n-1 for the handle");
  // Another role is not told of names that it cannot see.
  Client op(h);
  op.hello("op");
  const auto hidden = op.call("scene.describe", R"({"at":"Wall"})"), none = op.call("scene.describe", R"({"at":"Well"})");
  CHECK(errorKind(hidden) == "not_found");
  CHECK(errorKind(none) == "not_found");
  CHECK(errorMessage(none) == "no node at Well; scene.query lists the nodes");
}

TEST_CASE("Problems of an edit say what to do instead") {
  ViewWorld h(R"({"tokens": {"ed": "editor"}, "structure": "editor"})");
  Client ed(h);
  ed.hello("ed");
  const auto insert = [&](const std::string &rest) {
    const auto answer = ed.call("update.structure", R"({"edits":[{"edit":"insert",)" + rest + "}]}");
    std::string message = errorMessage(answer);
    h.tick();
    ed.drain();
    for (const auto &m : ed.inbox)
      if (const auto *p = m->member("params"); message.empty() && p && p->member("error"))
        message = p->member("error")->member("message")->str();
    ed.inbox.clear();
    return message;
  };
  const auto has = [](const std::string &text, const char *part) { return text.find(part) != std::string::npos; };
  CHECK(has(insert(R"("into":"Scene","text":"<Group/>")"), "leave into out"));
  CHECK(has(insert(R"("into":"Wall","text":"<Material/>")"), "it belongs in an Appearance"));
  CHECK(has(insert(R"("text":"<Group><Shape USE='Pad'/></Group>")"), "insert that one with node"));
  CHECK(has(insert(R"("text":"<Group><TimeSensor DEF='T'/></Group><ROUTE fromNode='T' fromField='isActive' toNode='Button' toField='enabled'/>")"),
            "use an addRoute edit"));
  CHECK_FALSE(has(insert(R"("text":"<Group><Shape USE='Nobody'/></Group>")"), "insert that one"));
}

TEST_CASE("scene.export can check that its text loads") {
  ViewWorld h;
  Client ed(h);
  ed.hello("ed");
  for (const char *encoding : {"XML", "ClassicVRML", "JSON"}) {
    const auto out = ed.call("scene.export", std::string(R"({"check":true,"encoding":")") + encoding + "\"}");
    REQUIRE(result(out));
    CHECK_MESSAGE(result(out)->member("loads")->boolean, encoding);
    CHECK_FALSE(result(out)->member("problem"));
  }
  CHECK_FALSE(result(ed.call("scene.export"))->member("loads"));
  CHECK_FALSE(result(ed.call("scene.export"))->member("valid"));
}

TEST_CASE("scene.export lists a size limit without calling the text invalid") {
  ViewWorld h(R"({"tokens": {"ed": "editor"}, "structure": "editor"})");
  Client ed(h);
  ed.hello("ed");
  std::string keys, values;
  for (int i = 0; i <= 1000; ++i) {
    keys += std::to_string(i) + " ";
    values += "0 ";
  }
  ed.call("update.structure", R"({"edits":[{"edit":"insert","text":"<ScalarInterpolator key=')" + keys + "' keyValue='" + values + R"('/>"}]})");
  h.tick();
  const auto out = *result(ed.call("scene.export", R"({"check":true})"));
  CHECK(out.member("valid")->boolean);
  REQUIRE(out.member("findings"));
  CHECK(out.member("findings")->array().at(0).str().find("1,000") != std::string::npos);
}

TEST_CASE("scene.export tells whether its text is valid, not only whether it loads") {
  ViewWorld h(R"({"tokens": {"ed": "editor"}, "structure": "editor"})");
  Client ed(h);
  ed.hello("ed");
  const auto checked = [&] { return *result(ed.call("scene.export", R"({"check":true})")); };
  CHECK(checked().member("valid")->boolean);
  CHECK_FALSE(checked().member("findings"));
  // An Inline or EXTERNPROTO that is not read here is no finding.
  ed.call("update.structure", R"({"edits":[{"edit":"insert","text":"<Inline url='\"room.x3d\"'/>"}]})");
  h.tick();
  CHECK(checked().member("valid")->boolean);
  ed.call("update.structure",
          R"({"edits":[{"edit":"insert","text":"<Shape><IndexedFaceSet coordIndex='0 1 9 -1'><Coordinate point='0 0 0 1 0 0 0 1 0'/></IndexedFaceSet></Shape>"}]})");
  h.tick();
  const auto out = checked();
  CHECK(out.member("loads")->boolean);
  CHECK_FALSE(out.member("valid")->boolean);
  REQUIRE(out.member("findings"));
  CHECK(out.member("findings")->array().at(0).str().find("error: IndexedFaceSet coordIndex refers to a missing coordinate") == 0);
}
