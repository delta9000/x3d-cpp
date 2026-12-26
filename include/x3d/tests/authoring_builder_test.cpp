// SceneBuilder (x3d/authoring.hpp): fluent construction, and each check it
// promises. Links only x3d_cpp::authoring, so it also pins that the builder
// needs nothing from the parse/runtime libraries.
#include "x3d/authoring.hpp"
#include "x3d/nodes/Appearance.hpp"
#include "x3d/nodes/Material.hpp"
#include "x3d/nodes/OrientationInterpolator.hpp"
#include "x3d/nodes/Shape.hpp"
#include "x3d/nodes/Sphere.hpp"
#include "x3d/nodes/TimeSensor.hpp"
#include "x3d/nodes/Transform.hpp"

#include <functional>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>

using namespace x3d::nodes;
using x3d::authoring::SceneBuilder;

static int failures = 0;

static void check(bool ok, const char *what) {
  if (!ok) {
    ++failures;
    std::cerr << "FAIL: " << what << "\n";
  }
}

// True when fn throws std::invalid_argument whose text contains `needle`.
static bool rejects(const std::function<void()> &fn, const std::string &needle) {
  try {
    fn();
  } catch (const std::invalid_argument &e) {
    if (std::string(e.what()).find(needle) != std::string::npos) return true;
    std::cerr << "  (message was: " << e.what() << ")\n";
  }
  return false;
}

static bool has(const std::string &text, const std::string &needle) {
  return text.find(needle) != std::string::npos;
}

int main() {
  SceneBuilder b;
  auto spin = b.add<Transform>().def("Spin").set("translation", "0 1 0");
  auto shape = spin.add<Shape>();
  auto red = shape.add<Appearance>().add<Material>().def("Red").with(
      [](Material &m) { m.setDiffuseColor({0.875f, 0.25f, 0.25f}); });
  shape.add<Sphere>().set("radius", 2.0f);
  // A second attach of one node is a USE.
  auto second = b.add<Transform>().add<Shape>();
  second.add<Appearance>().add(red);
  second.add("Box", "geometry").set("size", "1 2 3");

  auto clock = b.add<TimeSensor>().set("loop", "true").set("cycleInterval", 4.0);
  auto turn = b.add("OrientationInterpolator")
                  .set("key", "0 1")
                  .set("keyValue", "0 1 0 0 0 1 0 3.14");
  b.route(clock, "fraction_changed", turn, "set_fraction");
  b.route(turn, "value_changed", spin, "set_rotation"); // inputOutput alias

  check(spin->getChildren().size() == 1, "child attached through containerField");
  check(shape->getGeometry() != nullptr, "geometry slot filled");
  check(clock->getLoop(), "text set parsed a bool");

  x3d::authoring::Vrml97Writer writer;
  const auto wrl = writer.writeDocument(b.document());
  check(wrl.starts_with("#VRML V2.0 utf8\n") && has(wrl, "USE Red"),
        "authoring target exports VRML97 with shared nodes");
  check(writer.warnings().empty(), "VRML97 authoring scene is representable");

  // ---- every promised rejection ----
  check(rejects([&] { spin.add<Material>(); }, "has no field 'material'"),
        "child with no matching slot is rejected");
  check(rejects([&] { spin.add<Shape>("translation"); }, "does not hold nodes"),
        "attach to a value field is rejected");
  check(rejects([&] { spin.set("translatoin", "0 0 0"); }, "has no field"),
        "set on an unknown field is rejected");
  check(rejects([&] { spin.set("translation", "0 1"); }, "translation"),
        "short tuple is rejected");
  check(rejects([&] { spin.set("translation", 1.0f); }, "wrong C++ type"),
        "wrong typed value is rejected");
  check(rejects([&] { spin.set("children", "x"); }, "use add()"),
        "set on a node field is rejected");
  check(rejects([&] { b.add("NoSuchNode"); }, "unknown node type"),
        "unknown type name is rejected");
  check(rejects([&] { b.add<Shape>().def("Spin"); }, "already names"),
        "duplicate DEF is rejected");
  check(rejects([&] { b.route(clock, "fraction", turn, "set_fraction"); },
                "has no field 'fraction'"),
        "route from an unknown field is rejected");
  check(rejects([&] { b.route(turn, "set_fraction", spin, "rotation"); },
                "is not an output"),
        "route from an input is rejected");
  check(rejects([&] { b.route(clock, "fraction_changed", turn, "value_changed"); },
                "is not an input"),
        "route to an output is rejected");
  check(rejects([&] { b.route(clock, "fraction_changed", spin, "rotation"); },
                "different field types"),
        "route across field types is rejected");
  check(rejects([&] { b.route(clock, "set_fraction_changed", turn, "set_fraction"); },
                "has no field"),
        "set_/_changed aliases apply to inputOutput fields only");
  // The rejected add<Shape>().def("Spin") left a root behind; drop it so the
  // serialized scene below is exactly what was authored.
  b.document().scene.rootNodes.pop_back();

  const size_t routes = b.document().scene.routes.size();
  check(routes == 2, "rejected routes were not added");
  check(b.find("Red").shared() == red.shared(), "find by DEF");

  // Renaming an endpoint keeps its routes pointing at it.
  clock.def("Clock");
  check(b.document().scene.routes[0].fromNode == "Clock",
        "DEF rename follows into routes");
  check(b.document().scene.resolve("Clock") == clock.shared(), "rename rebinds");

  // Enum fields: an unknown token is rejected, for SFEnum and MFEnum alike.
  auto style = b.create("FontStyle");
  style.set("justify", "\"MIDDLE\" \"END\"");
  check(rejects([&] { style.set("justify", "\"MIDDLE\" \"SIDEWAYS\""); },
                "is not a value of"),
        "unknown MFEnum token is rejected");
  check(rejects([&] { style.set("style", "WOBBLY"); }, "is not a value of"),
        "unknown SFEnum token is rejected");

  // A document's own routes carry names only; a rename must follow them too.
  {
    x3d::authoring::X3DDocument parsed;
    auto a = std::make_shared<TimeSensor>();
    a->setDEF("A");
    auto t = std::make_shared<Transform>();
    t->setDEF("B");
    parsed.scene.addRootNode(a);
    parsed.scene.addRootNode(t);
    parsed.scene.routes.emplace_back("A", "fraction_changed", "B", "set_scale");
    SceneBuilder again(std::move(parsed));
    again.find("A").def("Clock2");
    check(again.document().scene.routes[0].fromNode == "Clock2",
          "rename follows a name-bound route");
    check(again.document().scene.routes[0].toNode == "B",
          "rename leaves the other endpoint alone");
  }

  x3d::authoring::X3DDocument doc = b.take();
  check(b.document().scene.rootNodes.empty(), "take leaves the builder empty");
  const std::string xml = x3d::authoring::XmlWriter{}.writeDocument(doc);
  check(has(xml, "<Transform DEF='Spin'") || has(xml, "<Transform DEF=\"Spin\""),
        "DEF written");
  check(has(xml, "USE='Red'") || has(xml, "USE=\"Red\""), "shared node is a USE");
  check(has(xml, "fromNode='Clock'") || has(xml, "fromNode=\"Clock\""),
        "route written with the named endpoint");
  // Both endpoints of the first route were unnamed: the source is named
  // first (_TimeSensor1, later renamed Clock), then the sink.
  check(has(xml, "toNode='_OrientationInterpolator2'") ||
            has(xml, "toNode=\"_OrientationInterpolator2\""),
        "unnamed endpoint got a generated DEF");
  check(has(xml, "<Sphere radius='2'") || has(xml, "<Sphere radius=\"2\""),
        "typed set written");
  check(has(xml, "<Box size='1 2 3'") || has(xml, "<Box size=\"1 2 3\""),
        "node by type name written");

  // ---- DEF names follow the X3D grammar ----
  {
    SceneBuilder names;
    auto node = names.add<Transform>();
    for (const char *bad : {"my cube", "1abc", "a#b", "-x", "a{b}"})
      check(rejects([&] { node.def(bad); }, "not a valid DEF name"), bad);
    node.def("Cube.001");
    check(node->getDEF() == "Cube.001", "an XML Name is accepted");

    x3d::authoring::NameAllocator alloc;
    const std::string a = alloc.make("my cube", "Node");
    const std::string b2 = alloc.make("my cube", "Node");
    const std::string c = alloc.make("1abc", "Node");
    const std::string d = alloc.make("", "Node");
    const std::string e = alloc.make("a#b{c}", "Node");
    const std::string f = alloc.make("", "Scope A");
    check(a == "my_cube" && b2 == "my_cube_2", "repeats get a suffix");
    check(c == "_1abc", "a leading digit gains '_'");
    check(d == "Node", "an empty name falls back");
    check(f == "Scope_A", "a fallback is cleaned like a wanted name");
    for (const auto &n : {a, b2, c, d, e, f})
      check(x3d::authoring::isValidDefName(n), "allocated names are valid");
  }

  // ---- a node attached twice is shared even without a DEF ----
  {
    SceneBuilder share;
    auto coord = share.create("Coordinate").set("point", "0 0 0 1 0 0");
    share.add<Shape>().add("PointSet", "geometry").add(coord);
    check(coord->getDEF().empty(), "a first attach adds no DEF");
    share.add<Shape>().add("PointSet", "geometry").add(coord);
    check(!coord->getDEF().empty(), "a second attach names the node");
    const std::string text = x3d::authoring::XmlWriter{}.writeDocument(share.document());
    check(has(text, "USE='" + coord->getDEF() + "'") ||
              has(text, "USE=\"" + coord->getDEF() + "\""),
          "the second attach writes a USE");

    // A node already in a document counts as attached.
    auto again = SceneBuilder(share.take());
    auto root = again.document().scene.rootNodes.front();
    check(root->getDEF().empty(), "an unshared root has no DEF");
    again.addRoot(root);
    check(!root->getDEF().empty(), "re-adding a parsed node shares it");
  }

  // ---- a ROUTE joins nodes of this builder's document only ----
  {
    SceneBuilder mine, other;
    auto clock = mine.add<TimeSensor>();
    auto turn = mine.add<OrientationInterpolator>();
    auto detached = mine.create<OrientationInterpolator>();
    auto foreign = other.add<OrientationInterpolator>();
    check(rejects([&] { mine.route(clock, "fraction_changed", detached, "set_fraction"); },
                  "not in this builder's document"),
          "route to a never-attached node is rejected");
    check(rejects([&] { mine.route(clock, "fraction_changed", foreign, "set_fraction"); },
                  "not in this builder's document"),
          "route to another builder's node is rejected");
    check(rejects([&] { mine.routeUnchecked(clock, "fraction_changed", detached, "x"); },
                  "not in this builder's document"),
          "routeUnchecked checks membership too");
    mine.route(clock, "fraction_changed", turn, "set_fraction");
    // A node attached under a root after an earlier route is found.
    auto later = mine.add<Transform>().add<OrientationInterpolator>("children");
    mine.route(clock, "fraction_changed", later, "set_fraction");
    check(mine.document().scene.routes.size() == 2, "only in-document routes were added");
  }

  // ---- range checks are reachable from x3d::authoring ----
  {
    SceneBuilder ranged;
    ranged.add<Shape>().add<Appearance>().add<Material>().with(
        [](Material &m) { m.setDiffuseColorUnchecked({2.0f, 0.0f, 0.0f}); });
    std::vector<x3d::core::RangeDiagnostic> out;
    x3d::authoring::collectRangeWarnings(ranged.document().scene.rootNodes, out);
    check(!out.empty(), "authoring::collectRangeWarnings reports an out-of-range value");
  }

  // ---- text values beyond float range are rejected ----
  {
    SceneBuilder far;
    auto t = far.add<Transform>();
    check(rejects([&] { t.set("translation", "1e39 0 0"); }, "outside float range"),
          "an SFVec3f component beyond float range is rejected");
    check(rejects([&] { t.set("translation", "inf 0 0"); }, "is not a number"),
          "a non-finite SFVec3f component is rejected");
  }

  // ---- editing: insert, remove, unroute, undefine ----
  {
    SceneBuilder ed;
    auto spin = ed.add<Transform>().def("Spin");
    auto clock = ed.add<TimeSensor>().def("Clock");
    auto turn = ed.add<OrientationInterpolator>().def("Turn");
    ed.route(clock, "fraction_changed", turn, "set_fraction");
    ed.route(turn, "value_changed", spin, "rotation");
    auto &scene = ed.document().scene;

    // insert at an index, into the roots and into a node slot
    auto first = ed.create<Shape>();
    ed.insert(nullptr, "", 0, first.shared());
    check(scene.rootNodes.front() == first.shared(), "insert at root index 0 goes first");
    auto a = ed.create<Transform>(), b = ed.create<Transform>();
    ed.insert(spin.shared(), "children", static_cast<std::size_t>(-1), a.shared());
    ed.insert(spin.shared(), "", 0, b.shared());
    check(spin->getChildren().size() == 2 && spin->getChildren()[0] == b.shared(),
          "insert into children honours the index");
    check(rejects([&] { ed.insert(a.shared(), "", 0, spin.shared()); }, "contains"),
          "inserting an ancestor below its descendant is rejected");
    auto app = ed.create<Appearance>();
    ed.insert(first.shared(), "appearance", 0, app.shared());
    check(rejects([&] { ed.insert(first.shared(), "appearance", 0, ed.create<Appearance>().shared()); },
                  "already holds a node"),
          "inserting into a full SFNode slot is rejected");

    // remove from an SFNode and an MFNode slot
    check(ed.remove(first.shared(), "appearance", 0) == app.shared() && !first->getAppearance(),
          "remove empties an SFNode slot");
    check(ed.remove(spin.shared(), "children", 0) == b.shared() && spin->getChildren().size() == 1,
          "remove takes the indexed child");
    check(rejects([&] { ed.remove(spin.shared(), "children", 5); }, "no node at index"),
          "removing past the end is rejected");

    // removing a routed node deletes its routes and DEF binding
    check(rejects([&] { ed.undefine(clock.shared()); }, "ROUTE"), "undefine refuses a routed DEF");
    std::size_t at = 0;
    while (scene.rootNodes[at] != clock.shared()) ++at;
    ed.remove(nullptr, "", at);
    check(scene.routes.size() == 1 && scene.routes[0].fromNode == "Turn",
          "removing a node deletes the ROUTEs that name it");
    check(!scene.resolve("Clock"), "removing a node unbinds its DEF");
    ed.insert(nullptr, "", static_cast<std::size_t>(-1), clock.shared());
    check(scene.resolve("Clock") == clock.shared(), "inserting it again binds its DEF again");

    // a node used twice keeps its DEF while one use remains
    auto shared = ed.create<Material>().def("Paint");
    auto app2 = ed.create<Appearance>();
    ed.insert(first.shared(), "appearance", 0, app2.shared());
    ed.insert(app2.shared(), "material", 0, shared.shared());
    auto other = ed.add<Shape>();
    auto app3 = ed.create<Appearance>();
    ed.insert(other.shared(), "appearance", 0, app3.shared());
    ed.insert(app3.shared(), "material", 0, shared.shared());
    check(rejects([&] { ed.undefine(shared.shared()); }, "more than one place"),
          "undefine refuses a node used twice");
    ed.remove(app2.shared(), "material", 0);
    check(scene.resolve("Paint") == shared.shared(), "a node still used elsewhere keeps its DEF");
    ed.undefine(shared.shared());
    check(!scene.resolve("Paint") && shared->getDEF().empty(), "undefine drops the name");

    // replacing the node in an SFNode slot frees its names, except for a node
    // that still has a place in the scene
    other.add<Box>().def("Block");
    other.add<Sphere>();
    check(!scene.resolve("Block"), "a replaced node's DEF is unbound");
    auto block = other.add<Box>().def("Block");
    check(scene.resolve("Block") == other->getGeometry(), "the freed name can be used again");
    first.add(block);
    other.add<Sphere>();
    check(scene.resolve("Block") == first->getGeometry(), "a replaced node used elsewhere keeps its DEF");
    // The new node may hold the old one's children, even in a detached parent.
    auto loose = ed.create<Shape>();
    auto paint = ed.create<Material>().def("Kept");
    ed.insert(loose.shared(), "appearance", 0, ed.create<Appearance>().shared());
    ed.insert(loose->getAppearance(), "material", 0, paint.shared());
    auto next = ed.create<Appearance>();
    ed.insert(next.shared(), "material", 0, paint.shared());
    loose.add(next);
    check(scene.resolve("Kept") == paint.shared(), "a node moved under the replacement keeps its DEF");

    // unroute
    ed.unroute(0);
    check(scene.routes.empty(), "unroute deletes the ROUTE");
    check(rejects([&] { ed.unroute(0); }, "no ROUTE"), "unroute past the end is rejected");
  }

  if (failures == 0) std::cout << "authoring_builder_test: OK\n";
  else std::cout << xml;
  return failures == 0 ? 0 : 1;
}
