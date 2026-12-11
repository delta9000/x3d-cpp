// pick_sensor_component_test.cpp — the §38 Picking component end to end:
// scenes parsed from X3D, the standard runtime attached, sensors read back.
// Covers each pick sensor's GEOMETRY and BOUNDS tests, sortOrder, the
// PickableGroup and layer objectType / matchCriterion / pickable rules, nested sensors,
// outputs in the sensor's frame, and a target animated through a ROUTE.

#include "doctest/doctest.h"

#include "X3DExecutionContext.hpp"
#include "X3DParse.hpp"
#include "X3DScene.hpp"
#include "X3DSceneBridge.hpp"

#include "x3d/nodes/LinePickSensor.hpp"
#include "x3d/nodes/PointPickSensor.hpp"
#include "x3d/nodes/PrimitivePickSensor.hpp"
#include "x3d/nodes/VolumePickSensor.hpp"

#include <cmath>
#include <memory>
#include <string>

using namespace x3d;
using namespace x3d::core;
using namespace x3d::nodes;
using namespace x3d::runtime;

namespace {

struct World {
  X3DDocument doc;
  X3DExecutionContext ctx;
  explicit World(const std::string &body, const InlineResolver &inlines = {})
      : doc(codec::parseDocument("<X3D profile='Full' version='4.0'><Scene>" + body +
                                 "</Scene></X3D>", codec::Encoding::XML, "",
                                 codec::localFileProtoResolver, inlines)) {
    Scene &scene = doc.getScene();
    ctx.buildSceneGraph(scene);
    ctx.buildFrom(scene);
    attachStandardRuntime(scene, ctx);
  }
  X3DNode *def(const std::string &name) { return doc.getScene().defs.at(name).get(); }
  template <class T> T *as(const std::string &name) { return dynamic_cast<T *>(def(name)); }
};

bool near(float a, float b, float eps = 1e-3f) { return std::fabs(a - b) < eps; }

// A horizontal segment along x from -5 to 5 at height y, z.
std::string segment(float y, float z = 0) {
  const std::string a = "-5 " + std::to_string(y) + " " + std::to_string(z);
  const std::string b = "5 " + std::to_string(y) + " " + std::to_string(z);
  return "<IndexedLineSet containerField='pickingGeometry' coordIndex='0 1 -1'>"
         "<Coordinate point='" + a + ", " + b + "'/></IndexedLineSet>";
}

} // namespace

TEST_CASE("LinePickSensor reports an expanded Inline as a direct and descendant target") {
  World world("<Transform DEF='Parent' translation='4 0 0'>"
              "<Inline DEF='Contents' url='&quot;synthetic&quot;'/></Transform>"
              "<Transform translation='4 0 0'>"
              "<LinePickSensor DEF='Direct' intersectionType='GEOMETRY'>" + segment(0) +
              "<Inline USE='Contents' containerField='pickTarget'/></LinePickSensor>"
              "<LinePickSensor DEF='Ancestor' intersectionType='GEOMETRY'>" + segment(0) +
              "<Transform USE='Parent' containerField='pickTarget'/></LinePickSensor>"
              "</Transform>",
              [](const auto &, const auto &) {
                auto child = codec::parseDocument(
                    "<X3D version='4.0'><Scene><Shape><Box/></Shape></Scene></X3D>");
                return std::make_shared<Scene>(std::move(child.scene));
              });
  REQUIRE(world.doc.scene.expandedInlineScenes.contains(world.def("Contents")));
  world.ctx.tick(1.0);
  for (const auto *name : {"Direct", "Ancestor"}) {
    CAPTURE(name);
    const auto *sensor = world.as<LinePickSensor>(name);
    REQUIRE(sensor);
    REQUIRE(sensor->getPickedGeometry().size() == 1);
    CHECK(sensor->getPickedGeometry().front().get() == world.def("Contents"));
    REQUIRE(sensor->getPickedPoint().size() == 2);
    CHECK(near(sensor->getPickedPoint().front().x, -1.0f));
  }
  auto *direct = world.as<LinePickSensor>("Direct");
  direct->setPickTarget({world.doc.scene.defs.at("Contents")});
  world.ctx.tick(2.0);
  REQUIRE(direct->getPickedGeometry().size() == 1);
  CHECK(direct->getPickedGeometry().front().get() == world.def("Contents"));
}

TEST_CASE("LinePickSensor GEOMETRY reports every crossing with normals and texture coordinates") {
  World w("<Transform translation='0 0 10'>"
          "<LinePickSensor DEF='S' intersectionType='GEOMETRY' sortOrder='ALL'>" + segment(0) +
          "<Shape containerField='pickTarget'><Sphere DEF='Ball' radius='2'/></Shape>"
          "</LinePickSensor></Transform>");
  // The target is the sensor's own child, so it sits in the sensor's frame.
  w.ctx.tick(1.0);
  auto *s = w.as<LinePickSensor>("S");
  REQUIRE(s->getIsActive());
  REQUIRE(s->getPickedGeometry().size() == 1);
  CHECK(s->getPickedGeometry()[0].get() == w.def("Ball"));
  REQUIRE(s->getPickedPoint().size() == 2);
  CHECK(near(s->getPickedPoint()[0].x, -2.0f));
  CHECK(near(s->getPickedPoint()[1].x, 2.0f));
  CHECK(near(s->getPickedPoint()[0].z, 0.0f)); // sensor-local, not world z=10
  REQUIRE(s->getPickedNormal().size() == 2);
  CHECK(near(s->getPickedNormal()[0].x, -1.0f));
  CHECK(near(s->getPickedNormal()[1].x, 1.0f));
  REQUIRE(s->getPickedTextureCoordinate().size() == 2);
  // §13.3.7: -X is s = 0.25, +X is s = 0.75, the equator t = 0.5.
  CHECK(near(s->getPickedTextureCoordinate()[0].x, 0.25f));
  CHECK(near(s->getPickedTextureCoordinate()[1].x, 0.75f));
  CHECK(near(s->getPickedTextureCoordinate()[0].y, 0.5f));
  CHECK(near(s->getPickedTextureCoordinate()[0].z, 0.0f));
}

TEST_CASE("LinePickSensor BOUNDS tests the bounding box, GEOMETRY the surface") {
  // The segment at y = z = 0.9 clears a unit-radius sphere but crosses its box.
  const std::string target = "<Shape containerField='pickTarget'><Sphere radius='1'/></Shape>";
  World w("<LinePickSensor DEF='B' intersectionType='BOUNDS'>" + segment(0.9f, 0.9f) + target +
          "</LinePickSensor>"
          "<LinePickSensor DEF='G' intersectionType='GEOMETRY'>" + segment(0.9f, 0.9f) + target +
          "</LinePickSensor>");
  w.ctx.tick(1.0);
  CHECK(w.as<LinePickSensor>("B")->getIsActive());
  REQUIRE(w.as<LinePickSensor>("B")->getPickedPoint().size() == 1);
  CHECK(near(w.as<LinePickSensor>("B")->getPickedPoint()[0].x, -1.0f));
  CHECK(near(w.as<LinePickSensor>("B")->getPickedNormal()[0].x, -1.0f));
  CHECK_FALSE(w.as<LinePickSensor>("G")->getIsActive());
}

TEST_CASE("LinePickSensor crosses a triangle mesh and interpolates its texture coordinates") {
  World w("<LinePickSensor DEF='S' intersectionType='GEOMETRY'>"
          "<IndexedLineSet containerField='pickingGeometry' coordIndex='0 1 -1'>"
          "<Coordinate point='0.25 0.4 5, 0.25 0.4 -5'/></IndexedLineSet>"
          "<Shape containerField='pickTarget'>"
          "<IndexedFaceSet DEF='Quad' coordIndex='0 1 2 3 -1' solid='false'>"
          "<Coordinate point='0 0 0, 1 0 0, 1 1 0, 0 1 0'/>"
          "<TextureCoordinate point='0 0, 1 0, 1 1, 0 1'/></IndexedFaceSet></Shape>"
          "</LinePickSensor>");
  w.ctx.tick(1.0);
  auto *s = w.as<LinePickSensor>("S");
  REQUIRE(s->getPickedPoint().size() == 1);
  CHECK(near(s->getPickedPoint()[0].z, 0.0f));
  CHECK(near(s->getPickedTextureCoordinate()[0].x, 0.25f));
  CHECK(near(s->getPickedTextureCoordinate()[0].y, 0.4f));
  CHECK(near(std::fabs(s->getPickedNormal()[0].z), 1.0f));
}

TEST_CASE("LinePickSensor reports the (s, t, r) of a TextureCoordinate3D") {
  World w("<LinePickSensor DEF='S' intersectionType='GEOMETRY'>"
          "<IndexedLineSet containerField='pickingGeometry' coordIndex='0 1 -1'>"
          "<Coordinate point='0.25 0.4 5, 0.25 0.4 -5'/></IndexedLineSet>"
          "<Shape containerField='pickTarget'>"
          "<IndexedFaceSet coordIndex='0 1 2 3 -1' solid='false'>"
          "<Coordinate point='0 0 0, 1 0 0, 1 1 0, 0 1 0'/>"
          "<TextureCoordinate3D point='0 0 0.5, 1 0 0.5, 1 1 1, 0 1 1'/>"
          "</IndexedFaceSet></Shape></LinePickSensor>");
  w.ctx.tick(1.0);
  auto *s = w.as<LinePickSensor>("S");
  REQUIRE(s->getPickedTextureCoordinate().size() == 1);
  CHECK(near(s->getPickedTextureCoordinate()[0].x, 0.25f));
  CHECK(near(s->getPickedTextureCoordinate()[0].y, 0.4f));
  CHECK(near(s->getPickedTextureCoordinate()[0].z, 0.7f)); // r runs 0.5 -> 1 over y
}

TEST_CASE("sortOrder selects and orders the picked geometry") {
  // The segment starts at x = -5, so the box at x = -3 is nearer.
  const std::string targets =
      "<Transform USE='TFar' containerField='pickTarget'/>"
      "<Transform USE='TNear' containerField='pickTarget'/>";
  auto sensor = [&](const char *def, const char *order) {
    return std::string("<LinePickSensor DEF='") + def + "' sortOrder='" + order + "'>" +
           segment(0) + targets + "</LinePickSensor>";
  };
  World w("<Transform DEF='TFar' translation='3 0 0'><Shape><Box DEF='Far' size='1 1 1'/></Shape></Transform>"
          "<Transform DEF='TNear' translation='-3 0 0'><Shape><Box DEF='Near' size='1 1 1'/></Shape></Transform>" +
          sensor("Closest", "CLOSEST") + sensor("All", "ALL") + sensor("Sorted", "ALL_SORTED") +
          sensor("Any", "ANY") + sensor("Unknown", "FURTHEST"));
  w.ctx.tick(1.0);
  auto picked = [&](const char *def) { return w.as<LinePickSensor>(def)->getPickedGeometry(); };
  REQUIRE(picked("Closest").size() == 1);
  CHECK(picked("Closest")[0].get() == w.def("Near"));
  REQUIRE(picked("All").size() == 2);
  CHECK(picked("All")[0].get() == w.def("Far")); // pickTarget order
  CHECK(picked("All")[1].get() == w.def("Near"));
  REQUIRE(picked("Sorted").size() == 2);
  CHECK(picked("Sorted")[0].get() == w.def("Near"));
  CHECK(picked("Sorted")[1].get() == w.def("Far"));
  // ALL_SORTED orders the points with their geometry.
  CHECK(w.as<LinePickSensor>("Sorted")->getPickedPoint()[0].x < 0.0f);
  REQUIRE(picked("Any").size() == 1);
  CHECK(picked("Any")[0].get() == w.def("Far")); // the first in pickTarget order
  REQUIRE(picked("Unknown").size() == 1);         // an unknown value acts as CLOSEST
  CHECK(picked("Unknown")[0].get() == w.def("Near"));
}

TEST_CASE("PickableGroup objectType, matchCriterion and pickable filter the targets") {
  auto world = [](const std::string &groupTypes, const std::string &sensorTypes,
                  const std::string &criterion, const std::string &pickable = "true") {
    return std::make_unique<World>(
        "<PickableGroup DEF='G' objectType='" + groupTypes + "' pickable='" + pickable + "'>"
        "<Shape><Box size='2 2 2'/></Shape></PickableGroup>"
        "<LinePickSensor DEF='S' objectType='" + sensorTypes + "' matchCriterion='" + criterion +
        "'>" + segment(0) + "<PickableGroup USE='G' containerField='pickTarget'/></LinePickSensor>");
  };
  auto active = [&](const std::string &g, const std::string &s, const std::string &c,
                    const std::string &p = "true") {
    auto w = world(g, s, c, p);
    w->ctx.tick(1.0);
    return w->as<LinePickSensor>("S")->getIsActive();
  };
  CHECK(active("\"WATER\"", "\"WATER\" \"GROUND\"", "MATCH_ANY"));
  CHECK_FALSE(active("\"WATER\"", "\"WATER\" \"GROUND\"", "MATCH_EVERY"));
  CHECK(active("\"WATER\" \"GROUND\"", "\"WATER\" \"GROUND\"", "MATCH_EVERY"));
  CHECK(active("\"WATER\"", "\"WATER\" \"GROUND\"", "MATCH_ONLY_ONE"));
  CHECK_FALSE(active("\"WATER\" \"GROUND\"", "\"WATER\" \"GROUND\"", "MATCH_ONLY_ONE"));
  CHECK_FALSE(active("\"GROUND\"", "\"WATER\"", "MATCH_ANY"));
  CHECK(active("\"ALL\"", "\"WATER\"", "MATCH_EVERY"));
  CHECK(active("\"WATER\"", "\"ALL\"", "MATCH_ANY"));
  CHECK_FALSE(active("\"NONE\" \"WATER\"", "\"WATER\"", "MATCH_ANY"));
  CHECK_FALSE(active("\"WATER\"", "\"NONE\"", "MATCH_ANY"));
  CHECK_FALSE(active("\"ALL\"", "\"ALL\"", "MATCH_ANY", "false"));
}

TEST_CASE("a PickableGroup above the target applies, and pickable=false hides its subtree") {
  World w("<PickableGroup objectType='\"GROUND\"'><Transform DEF='T'>"
          "<Shape><Box size='2 2 2'/></Shape></Transform></PickableGroup>"
          "<LinePickSensor DEF='Water' objectType='\"WATER\"'>" + segment(0) +
          "<Transform USE='T' containerField='pickTarget'/></LinePickSensor>"
          "<LinePickSensor DEF='Ground' objectType='\"GROUND\"'>" + segment(0) +
          "<Transform USE='T' containerField='pickTarget'/></LinePickSensor>"
          "<Transform DEF='Root'><PickableGroup pickable='false'>"
          "<Shape><Box size='2 2 2'/></Shape></PickableGroup></Transform>"
          "<LinePickSensor DEF='Hidden'>" + segment(0) +
          "<Transform USE='Root' containerField='pickTarget'/></LinePickSensor>");
  w.ctx.tick(1.0);
  CHECK_FALSE(w.as<LinePickSensor>("Water")->getIsActive());
  CHECK(w.as<LinePickSensor>("Ground")->getIsActive());
  CHECK_FALSE(w.as<LinePickSensor>("Hidden")->getIsActive());
}

TEST_CASE("a Layer's and a LayoutLayer's objectType and pickable filter the pick sensors in it") {
  // §35.3.1: a layer's objectType labels classify it for pick sensors, as a
  // PickableGroup's do, and a layer with pickable FALSE takes no part in picking.
  auto active = [](const std::string &layer, const std::string &layerTypes,
                   const std::string &sensorTypes, const std::string &pickable = "true") {
    World w("<LayerSet order='1'><" + layer + " objectType='" + layerTypes + "' pickable='" +
            pickable + "'>"
            "<Transform DEF='T'><Shape><Box size='2 2 2'/></Shape></Transform>"
            "<LinePickSensor DEF='S' objectType='" + sensorTypes + "'>" + segment(0) +
            "<Transform USE='T' containerField='pickTarget'/></LinePickSensor>"
            "</" + layer + "></LayerSet>");
    w.ctx.tick(1.0);
    return w.as<LinePickSensor>("S")->getIsActive();
  };
  for (const std::string layer : {"Layer", "LayoutLayer"}) {
    CAPTURE(layer);
    CHECK(active(layer, "\"ALL\"", "\"WATER\""));
    CHECK(active(layer, "\"WATER\"", "\"WATER\""));
    CHECK_FALSE(active(layer, "\"TERRAIN\"", "\"WATER\""));
    CHECK_FALSE(active(layer, "\"NONE\"", "\"ALL\""));
    CHECK_FALSE(active(layer, "\"ALL\"", "\"ALL\"", "false"));
  }
}

TEST_CASE("a nested pick sensor's targets are not an outer sensor's candidates") {
  World w("<LinePickSensor DEF='Outer' sortOrder='ALL'>" + segment(0) +
          "<Group containerField='pickTarget'>"
          "<LinePickSensor>" + segment(0) +
          "<Shape containerField='pickTarget'><Box DEF='Inner' size='2 2 2'/></Shape></LinePickSensor>"
          "<Transform translation='3 0 0'><Shape><Box DEF='Own' size='1 1 1'/></Shape></Transform>"
          "</Group></LinePickSensor>");
  w.ctx.tick(1.0);
  auto *s = w.as<LinePickSensor>("Outer");
  REQUIRE(s->getPickedGeometry().size() == 1);
  CHECK(s->getPickedGeometry()[0].get() == w.def("Own"));
}

TEST_CASE("PointPickSensor reports the picking points inside the target") {
  World w("<Transform translation='1 0 0'>"
          "<PointPickSensor DEF='G' intersectionType='GEOMETRY'>"
          "<PointSet containerField='pickingGeometry'>"
          "<Coordinate point='-1 0 0, 2 2 2, -1.65 0.65 0.65'/></PointSet>"
          "<Transform containerField='pickTarget' translation='-1 0 0'>"
          "<Shape><Sphere DEF='Ball' radius='1'/></Shape></Transform>"
          "</PointPickSensor>"
          "<PointPickSensor DEF='B'>"
          "<PointSet containerField='pickingGeometry'>"
          "<Coordinate point='-1 0 0, 2 2 2, -1.65 0.65 0.65'/></PointSet>"
          "<Transform containerField='pickTarget' translation='-1 0 0'>"
          "<Shape><Sphere radius='1'/></Shape></Transform>"
          "</PointPickSensor></Transform>");
  w.ctx.tick(1.0);
  auto *g = w.as<PointPickSensor>("G");
  REQUIRE(g->getIsActive());
  CHECK(g->getPickedGeometry()[0].get() == w.def("Ball"));
  // Only the first point is inside the sphere; the third is inside its box.
  REQUIRE(g->getPickedPoint().size() == 1);
  CHECK(near(g->getPickedPoint()[0].x, -1.0f)); // sensor-local
  auto *b = w.as<PointPickSensor>("B");
  CHECK(b->getPickedPoint().size() == 2);
}

TEST_CASE("PointPickSensor tests points against a closed mesh by parity") {
  // A closed unit cube as an IndexedFaceSet.
  const std::string cube =
      "<IndexedFaceSet DEF='Cube' coordIndex='0 3 2 1 -1 4 5 6 7 -1 0 1 5 4 -1 2 3 7 6 -1 "
      "1 2 6 5 -1 0 4 7 3 -1'><Coordinate point='0 0 0, 1 0 0, 1 1 0, 0 1 0, "
      "0 0 1, 1 0 1, 1 1 1, 0 1 1'/></IndexedFaceSet>";
  World w("<PointPickSensor DEF='S' intersectionType='GEOMETRY'>"
          "<PointSet containerField='pickingGeometry'>"
          "<Coordinate point='0.5 0.5 0.5, 1.5 0.5 0.5'/></PointSet>"
          "<Shape containerField='pickTarget'>" + cube + "</Shape></PointPickSensor>");
  w.ctx.tick(1.0);
  auto *s = w.as<PointPickSensor>("S");
  REQUIRE(s->getPickedPoint().size() == 1);
  CHECK(near(s->getPickedPoint()[0].x, 0.5f));
}

TEST_CASE("PrimitivePickSensor intersects primitives, meshes and scaled volumes") {
  // A sphere of radius 1 at the origin. Targets: a box whose face is 0.9 away
  // (hit), a box whose corner region is 0.9, 0.9, 0.9 away (box overlaps the
  // sphere's bounds, not the sphere), and a large triangle slicing through the
  // sphere with no vertex inside it.
  World w("<PrimitivePickSensor DEF='S' intersectionType='GEOMETRY' sortOrder='ALL'>"
          "<Sphere containerField='pickingGeometry' radius='1'/>"
          "<Transform containerField='pickTarget' translation='1.4 0 0'>"
          "<Shape><Box DEF='Face' size='1 1 1'/></Shape></Transform>"
          "<Transform containerField='pickTarget' translation='1.4 1.4 1.4'>"
          "<Shape><Box DEF='Corner' size='1 1 1'/></Shape></Transform>"
          "<Shape containerField='pickTarget'>"
          "<IndexedFaceSet DEF='Slice' coordIndex='0 1 2 -1' solid='false'>"
          "<Coordinate point='-10 -10 0.5, 10 -10 0.5, 0 10 0.5'/></IndexedFaceSet></Shape>"
          "</PrimitivePickSensor>"
          // A sphere whose bounding box reaches into the picking sphere while
          // the sphere itself stays outside it.
          "<Transform DEF='Ball' translation='0.95 0.95 0.95'><Shape><Sphere radius='0.5'/></Shape></Transform>"
          "<PrimitivePickSensor DEF='Bounds' intersectionType='BOUNDS'>"
          "<Sphere containerField='pickingGeometry' radius='1'/>"
          "<Transform USE='Ball' containerField='pickTarget'/></PrimitivePickSensor>"
          "<PrimitivePickSensor DEF='Exact' intersectionType='GEOMETRY'>"
          "<Sphere containerField='pickingGeometry' radius='1'/>"
          "<Transform USE='Ball' containerField='pickTarget'/></PrimitivePickSensor>"
          // Scaled 3x in x the picking sphere is an ellipsoid reaching x = 3.
          "<Transform DEF='Away' translation='2.5 0 0'><Shape><Sphere radius='0.3'/></Shape></Transform>"
          "<Transform scale='3 1 1'>"
          "<PrimitivePickSensor DEF='Scaled' intersectionType='GEOMETRY'>"
          "<Sphere containerField='pickingGeometry' radius='1'/>"
          "<Transform USE='Away' containerField='pickTarget'/></PrimitivePickSensor></Transform>"
          "<PrimitivePickSensor DEF='Unscaled' intersectionType='GEOMETRY'>"
          "<Sphere containerField='pickingGeometry' radius='1'/>"
          "<Transform USE='Away' containerField='pickTarget'/></PrimitivePickSensor>");
  w.ctx.tick(1.0);
  auto *s = w.as<PrimitivePickSensor>("S");
  REQUIRE(s->getPickedGeometry().size() == 2);
  CHECK(s->getPickedGeometry()[0].get() == w.def("Face"));
  CHECK(s->getPickedGeometry()[1].get() == w.def("Slice"));
  CHECK(w.as<PrimitivePickSensor>("Bounds")->getIsActive());
  CHECK_FALSE(w.as<PrimitivePickSensor>("Exact")->getIsActive());
  CHECK(w.as<PrimitivePickSensor>("Scaled")->getIsActive());
  CHECK_FALSE(w.as<PrimitivePickSensor>("Unscaled")->getIsActive());
}

TEST_CASE("PrimitivePickSensor cones and cylinders, closest by apex distance") {
  World w("<PrimitivePickSensor DEF='Cone' intersectionType='GEOMETRY' sortOrder='CLOSEST'>"
          "<Cone containerField='pickingGeometry' bottomRadius='1' height='4'/>"
          "<Transform containerField='pickTarget' translation='0 -1.5 0'>"
          "<Shape><Sphere DEF='Low' radius='0.2'/></Shape></Transform>"
          "<Transform containerField='pickTarget' translation='0 1.5 0'>"
          "<Shape><Sphere DEF='High' radius='0.2'/></Shape></Transform>"
          "<Transform containerField='pickTarget' translation='0.9 1.5 0'>"
          "<Shape><Sphere DEF='Outside' radius='0.2'/></Shape></Transform>"
          "</PrimitivePickSensor>"
          "<PrimitivePickSensor DEF='Cyl' intersectionType='GEOMETRY' sortOrder='ALL'>"
          "<Cylinder containerField='pickingGeometry' radius='1' height='2'/>"
          "<Transform containerField='pickTarget' translation='0.9 0.9 0'>"
          "<Shape><Sphere DEF='Rim' radius='0.2'/></Shape></Transform>"
          "<Transform containerField='pickTarget' translation='0.9 0.9 0.9'>"
          "<Shape><Sphere radius='0.2'/></Shape></Transform></PrimitivePickSensor>");
  w.ctx.tick(1.0);
  auto *cone = w.as<PrimitivePickSensor>("Cone");
  REQUIRE(cone->getPickedGeometry().size() == 1);
  CHECK(cone->getPickedGeometry()[0].get() == w.def("High")); // nearer the apex at y = 2
  auto *cyl = w.as<PrimitivePickSensor>("Cyl");
  REQUIRE(cyl->getPickedGeometry().size() == 1);
  CHECK(cyl->getPickedGeometry()[0].get() == w.def("Rim"));
}

TEST_CASE("VolumePickSensor picks targets with a vertex inside the hull") {
  // The picking volume: the convex hull of a tetrahedron's points.
  const std::string hull =
      "<IndexedFaceSet containerField='pickingGeometry' coordIndex='0 1 2 -1 0 1 3 -1 0 2 3 -1 1 2 3 -1'>"
      "<Coordinate point='0 0 0, 4 0 0, 0 4 0, 0 0 4'/></IndexedFaceSet>";
  World w("<VolumePickSensor DEF='G' intersectionType='GEOMETRY' sortOrder='ALL_SORTED'>" + hull +
          "<Shape containerField='pickTarget'><PointSet DEF='Inside'>"
          "<Coordinate point='0.5 0.5 0.5'/></PointSet></Shape>"
          "<Shape containerField='pickTarget'><IndexedFaceSet DEF='Through' coordIndex='0 1 2 -1'>"
          "<Coordinate point='-5 1 1, 5 1 -9, 5 1 11'/></IndexedFaceSet></Shape>"
          "<Shape containerField='pickTarget'><PointSet DEF='Out'>"
          "<Coordinate point='3 3 3'/></PointSet></Shape>"
          "</VolumePickSensor>"
          "<VolumePickSensor DEF='B' sortOrder='ALL'>" + hull +
          "<Shape containerField='pickTarget'><IndexedFaceSet coordIndex='0 1 2 -1'>"
          "<Coordinate point='-5 1 1, 5 1 -9, 5 1 11'/></IndexedFaceSet></Shape>"
          "</VolumePickSensor>");
  w.ctx.tick(1.0);
  auto *g = w.as<VolumePickSensor>("G");
  // §38.4.5 is vertex-based: the triangle through the volume has no vertex in it.
  REQUIRE(g->getPickedGeometry().size() == 1);
  CHECK(g->getPickedGeometry()[0].get() == w.def("Inside"));
  CHECK(w.as<VolumePickSensor>("B")->getIsActive());
}

TEST_CASE("an animated target toggles isActive and posts each edge once") {
  World w("<TimeSensor DEF='Clock' cycleInterval='4' loop='true'/>"
          "<PositionInterpolator DEF='Move' key='0 0.5 1' keyValue='0 10 0, 0 0 0, 0 10 0'/>"
          "<Transform DEF='Mover' translation='0 10 0'><Shape><Box DEF='Target' size='1 1 1'/></Shape></Transform>"
          "<LinePickSensor DEF='S'>" + segment(0) +
          "<Transform USE='Mover' containerField='pickTarget'/></LinePickSensor>"
          "<ROUTE fromNode='Clock' fromField='fraction_changed' toNode='Move' toField='set_fraction'/>"
          "<ROUTE fromNode='Move' fromField='value_changed' toNode='Mover' toField='set_translation'/>");
  auto *s = w.as<LinePickSensor>("S");
  w.ctx.tick(0.0);
  CHECK_FALSE(s->getIsActive());
  w.ctx.tick(2.0); // fraction 0.5: the box sits on the segment
  w.ctx.tick(2.01);
  CHECK(s->getIsActive());
  REQUIRE(s->getPickedGeometry().size() == 1);
  CHECK(s->getPickedGeometry()[0].get() == w.def("Target"));
  w.ctx.tick(3.5); // fraction 0.875: the box has moved off
  w.ctx.tick(3.51);
  CHECK_FALSE(s->getIsActive());
  CHECK(s->getPickedGeometry().empty());
}
