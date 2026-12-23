#include "RuntimeSession.hpp"
#include "doctest/doctest.h"
#include "X3DParse.hpp"
#include "UnitConversion.hpp"
#include "XmlWriter.hpp"
#include "x3d/nodes/TextureTransform.hpp"

#include <algorithm>
#include <any>
#include <cmath>
#include <memory>
#include <string>
#include <utility>
#include <vector>

using namespace x3d::runtime;
using namespace x3d::runtime::extract;
using namespace x3d::core;

TEST_SUITE_BEGIN("runtime_session_units");

TEST_CASE("UNIT runtime: spline velocity follows length units and the driving cycle duration") {
  for (const int cycle : {4, 8}) {
    CAPTURE(cycle);
    const auto xml = std::string(R"(<X3D profile='Full' version='4.0'>
      <head><unit category='length' name='cm' conversionFactor='0.01'/></head><Scene>
      <TimeSensor DEF='Clock' loop='true' cycleInterval=')") + std::to_string(cycle) + R"('/>
      <SplinePositionInterpolator DEF='Path' key='0 1' keyValue='0 0 0 100 0 0'
        keyVelocity='100 0 0 100 0 0'/>
      <SplinePositionInterpolator2D DEF='Path2D' key='0 1' keyValue='0 0 100 0'
        keyVelocity='100 0 100 0'/>
      <ROUTE fromNode='Clock' fromField='fraction_changed' toNode='Path' toField='set_fraction'/>
      <ROUTE fromNode='Clock' fromField='fraction_changed' toNode='Path2D' toField='set_fraction'/>
    </Scene></X3D>)";
    auto session = RuntimeSession::create(x3d::codec::parseDocument(xml));
    REQUIRE(session->routes().routesAdded == 2);
    auto path = session->scene().resolve("Path"), path2d = session->scene().resolve("Path2D");
    REQUIRE(path);
    REQUIRE(path2d);
    session->tick(0);
    // A one-metre displacement with matching endpoint velocities yields a
    // uniform one metre per cycle. Check the same interval in seconds for both cycles.
    for (const double time : {0.25, 1.0}) {
      session->tick(time);
      CHECK(std::any_cast<SFVec3f>(findField(*path, "value_changed")->get(*path)).x ==
            doctest::Approx(time / cycle));
      CHECK(std::any_cast<SFVec2f>(findField(*path2d, "value_changed")->get(*path2d)).x ==
            doctest::Approx(time / cycle));
    }
  }
}

TEST_CASE("UNIT runtime: equivalent authored length and angle geometry") {
  auto scene = [](bool altered) {
    std::string head = altered ?
      "<head><unit category='length' name='cm' conversionFactor='0.01'/>"
      "<unit category='angle' name='degree' conversionFactor='0.017453292519943295'/></head>" : "";
    std::string fields = altered ? "translation='100 200 300' rotation='0 0 2 90'" :
                                   "translation='1 2 3' rotation='0 0 2 1.5707963267948966'";
    return RuntimeSession::create(x3d::codec::parseDocument(
      "<X3D profile='Interchange' version='4.0'>" + head +
      "<Scene><Transform DEF='T' " + fields + "><Shape><Box DEF='B' size='" +
      (altered ? "200 400 600" : "2 4 6") + "'/></Shape></Transform></Scene></X3D>",
      x3d::codec::Encoding::XML));
  };
  auto initial = scene(false), altered = scene(true);
  const auto a = initial->fullSnapshot(), b = altered->fullSnapshot();
  REQUIRE(a.added.size() == 1);
  REQUIRE(b.added.size() == 1);
  const auto &ia = initial->extractor().item(a.added.front());
  const auto &ib = altered->extractor().item(b.added.front());
  for (int i = 0; i < 16; ++i)
    CHECK(ia.worldTransform.m[i] == doctest::Approx(ib.worldTransform.m[i]));
  CHECK(ia.mesh->positions == ib.mesh->positions);
  auto t = altered->scene().resolve("T");
  CHECK(std::any_cast<SFRotation>(findField(*t, "rotation")->get(*t)).z == 2);
}

TEST_CASE("UNIT runtime: routed motion, defaults, and subsequent writes use initial units") {
  auto doc = x3d::codec::parseDocument(R"(
    <X3D profile='Interchange' version='4.0'>
    <head><unit category='length' name='cm' conversionFactor='0.01'/></head>
    <Scene><Transform DEF='Mover'><Shape><Box DEF='Default'/></Shape></Transform>
    <TimeSensor DEF='Clock' cycleInterval='4' loop='true'/>
    <PositionInterpolator DEF='Path' key='0 1' keyValue='0 0 0 1000 0 0'/>
    <ROUTE fromNode='Clock' fromField='fraction_changed' toNode='Path' toField='set_fraction'/>
    <ROUTE fromNode='Path' fromField='value_changed' toNode='Mover' toField='translation'/>
    </Scene></X3D>)", x3d::codec::Encoding::XML);
  auto session = RuntimeSession::create(std::move(doc));
  auto box = session->scene().resolve("Default"), mover = session->scene().resolve("Mover");
  CHECK(std::any_cast<SFVec3f>(findField(*box, "size")->get(*box)).x == 2);
  session->tick(0); session->tick(1);
  CHECK(std::any_cast<SFVec3f>(findField(*mover, "translation")->get(*mover)).x == doctest::Approx(2.5));
  session->context().buildFrom(session->scene());
  session->context().buildSceneGraph(session->scene());
  auto path = session->scene().resolve("Path");
  CHECK(std::any_cast<std::vector<SFVec3f>>(findField(*path, "keyValue")->get(*path)).back().x == 10);
  CHECK(session->context().writeField(mover.get(), "translation", SFVec3f{7,0,0}) == FieldWriteResult::Ok);
  session->context().buildSceneGraph(session->scene());
  CHECK(std::any_cast<SFVec3f>(findField(*mover, "translation")->get(*mover)).x == 7);
}

TEST_CASE("UNIT runtime: Inline and EXTERNPROTO use their source units") {
  const std::string childText = R"(<X3D profile='Interchange' version='4.0'>
    <head><unit category='length' name='cm' conversionFactor='0.01'/></head><Scene>
    <ProtoDeclare name='Q'><ProtoInterface><field name='v' type='SFVec3f'
      accessType='initializeOnly'/></ProtoInterface><ProtoBody><Transform><IS>
      <connect nodeField='translation' protoField='v'/></IS></Transform></ProtoBody></ProtoDeclare>
    <ProtoDeclare name='P'><ProtoInterface><field name='custom' type='SFVec3f'
      accessType='initializeOnly' value='3 4 5'/></ProtoInterface><ProtoBody>
      <Transform translation='100 0 0'><Shape><Box size='200 400 600'/></Shape>
      <Transform><IS><connect nodeField='translation' protoField='custom'/></IS></Transform>
      <ProtoInstance name='Q'><fieldValue name='v' value='100 0 0'/></ProtoInstance>
      </Transform></ProtoBody></ProtoDeclare>
    <Shape><Box size='200 400 600'/></Shape></Scene></X3D>)";
  auto child = x3d::codec::parseDocument(childText);
  x3d::codec::ProtoDeclarationResolver proto =
    [&](const std::vector<std::string> &, const std::string &) { return child.scene.findProto("P"); };
  InlineResolver inl = [&](const std::vector<std::string> &, const std::string &) {
    return std::make_shared<Scene>(x3d::codec::parseDocument(childText).scene);
  };
  auto doc = x3d::codec::parseDocument(R"(<X3D profile='Interchange' version='4.0'>
    <head><unit category='length' name='km' conversionFactor='1000'/></head>
    <Scene><ExternProtoDeclare name='P' url='"memory#P"'>
    <field name='custom' type='SFVec3f' accessType='initializeOnly'/></ExternProtoDeclare>
    <Inline url='"memory"'/><ProtoInstance DEF='External' name='P'/></Scene></X3D>)",
    x3d::codec::Encoding::XML, "", proto, inl);
  // Codec output before entering runtime retains the author's numbers and UNIT.
  x3d::codec::XmlWriter writer;
  auto authored = x3d::codec::parseDocument(writer.writeDocument(doc),
    x3d::codec::Encoding::XML, "", proto, inl);
  CHECK(authored.head.units[0].conversionFactor == 1000);
  REQUIRE(authored.scene.expandedInlineScenes.size() == 1);
  const auto &authoredChild = *authored.scene.expandedInlineScenes.begin()->second;
  REQUIRE(authoredChild.rootNodes.size() == 1);
  auto authoredBox = std::any_cast<std::shared_ptr<X3DNode>>(
    findField(*authoredChild.rootNodes.front(), "geometry")->get(*authoredChild.rootNodes.front()));
  REQUIRE(authoredBox);
  CHECK(std::any_cast<SFVec3f>(findField(*authoredBox, "size")->get(*authoredBox)) == SFVec3f{200,400,600});
  auto session = RuntimeSession::create(std::move(doc));
  auto snapshot = session->fullSnapshot();
  REQUIRE(snapshot.added.size() == 2);
  for (auto id : snapshot.added) {
    const auto &mesh = session->extractor().item(id).mesh;
    REQUIRE_FALSE(mesh->positions.empty());
    float maxX = 0;
    for (const auto &position : mesh->positions) maxX = std::max(maxX, std::abs(position.x));
    CHECK(maxX == doctest::Approx(1));
  }
  auto primary = session->scene().resolve("External");
  REQUIRE(primary);
  CHECK(std::any_cast<SFVec3f>(findField(*primary, "translation")->get(*primary)).x == 1);
  std::vector<std::shared_ptr<X3DNode>> children =
    std::any_cast<MFNode>(findField(*primary, "children")->get(*primary));
  REQUIRE(children.size() == 3);
  CHECK(std::any_cast<SFVec3f>(findField(*children[1], "translation")->get(*children[1])).x == doctest::Approx(0.03));
  CHECK(std::any_cast<SFVec3f>(findField(*children[2], "translation")->get(*children[2])).x == 1);

  auto lazyDoc = x3d::codec::parseDocument(R"(<X3D profile='Interchange' version='4.0'>
    <head><unit category='length' name='km' conversionFactor='1000'/></head>
    <Scene><Inline DEF='Lazy' load='false' url='"memory"'/></Scene></X3D>)",
    x3d::codec::Encoding::XML, "", proto, inl);
  SessionOptions options; options.inlineResolver = inl;
  auto lazy = RuntimeSession::create(std::move(lazyDoc), options);
  CHECK(lazy->fullSnapshot().added.empty());
  CHECK(lazy->context().writeField(lazy->scene().resolve("Lazy").get(), "load", true) == FieldWriteResult::Ok);
  lazy->tick(0);
  auto loaded = lazy->fullSnapshot();
  REQUIRE(loaded.added.size() == 1);
  float maxX = 0;
  for (const auto &p : lazy->extractor().item(loaded.added.front()).mesh->positions)
    maxX = std::max(maxX, std::abs(p.x));
  CHECK(maxX == doctest::Approx(1));
}

TEST_CASE("UNIT runtime: custom PROTO values convert independently at dimensional IS targets") {
  auto doc = x3d::codec::parseDocument(R"(<X3D profile='Interchange' version='4.0'>
    <head><unit category='length' name='cm' conversionFactor='0.01'/></head>
    <Scene><ProtoDeclare name='P'><ProtoInterface>
    <field name='v' type='SFVec3f' accessType='initializeOnly' value='50 60 70'/>
    </ProtoInterface><ProtoBody><Transform><IS>
    <connect nodeField='translation' protoField='v'/><connect nodeField='scale' protoField='v'/>
    </IS><Shape><Box/></Shape></Transform></ProtoBody></ProtoDeclare>
    <ProtoInstance DEF='Override' name='P'><fieldValue name='v' value='100 200 300'/></ProtoInstance>
    <ProtoInstance DEF='Default' name='P'/></Scene></X3D>)");
  auto session = RuntimeSession::create(std::move(doc));
  auto override = session->scene().resolve("Override"), defaults = session->scene().resolve("Default");
  REQUIRE(override); REQUIRE(defaults);
  CHECK(std::any_cast<SFVec3f>(findField(*override, "translation")->get(*override)).x == 1);
  CHECK(std::any_cast<SFVec3f>(findField(*override, "scale")->get(*override)).x == 100);
  CHECK(std::any_cast<SFVec3f>(findField(*defaults, "translation")->get(*defaults)).x == doctest::Approx(0.5));
  CHECK(std::any_cast<SFVec3f>(findField(*defaults, "scale")->get(*defaults)).x == 50);
}

TEST_CASE("UNIT runtime: HAnim bind pose and displacement match initial units") {
  auto make = [](bool altered) {
    const std::string head = altered ?
      "<head><unit category='length' name='cm' conversionFactor='0.01'/>"
      "<unit category='angle' name='degree' conversionFactor='0.017453292519943295'/></head>" : "";
    const std::string position = altered ? "100 0 0" : "1 0 0";
    const std::string rotation = altered ? "0 0 1 90" : "0 0 1 1.5707963267948966";
    const std::string displacement = altered ? "0 0 100" : "0 0 1";
    const std::string points = altered ? "0 0 0 100 0 0 0 100 0" : "0 0 0 1 0 0 0 1 0";
    return RuntimeSession::create(x3d::codec::parseDocument(
      "<X3D profile='Full' version='4.0'>" + head + "<Scene>"
      "<HAnimHumanoid jointBindingPositions='" + position + "' jointBindingRotations='" + rotation + "'>"
      "<HAnimJoint DEF='J' containerField='skeleton' translation='" + position + "' rotation='" + rotation + "' "
      "skinCoordIndex='0 1 2' skinCoordWeight='1 1 1'>"
      "<HAnimDisplacer containerField='displacers' coordIndex='0' weight='1' displacements='" + displacement + "'/>"
      "</HAnimJoint><HAnimJoint USE='J' containerField='joints'/>"
      "<Coordinate DEF='C' containerField='skinCoord' point='" + points + "'/>"
      "<Shape containerField='skin'><IndexedFaceSet coordIndex='0 1 2 -1'>"
      "<Coordinate USE='C'/></IndexedFaceSet></Shape></HAnimHumanoid></Scene></X3D>"));
  };
  auto initial = make(false), altered = make(true);
  const auto a = initial->fullSnapshot(), b = altered->fullSnapshot();
  REQUIRE(a.added.size() == 1); REQUIRE(b.added.size() == 1);
  REQUIRE(initial->extractor().item(a.added.front()).skin.has_value());
  REQUIRE(altered->extractor().item(b.added.front()).skin.has_value());
  const auto ia = initial->extractor().deformedMesh(a.added.front());
  const auto ib = altered->extractor().deformedMesh(b.added.front());
  REQUIRE(ia.positions.size() == 3); REQUIRE(ib.positions.size() == 3);
  CHECK(ia.positions.front().z == doctest::Approx(1));
  for (std::size_t i = 0; i < ia.positions.size(); ++i) {
    CHECK(ia.positions[i].x == doctest::Approx(ib.positions[i].x));
    CHECK(ia.positions[i].y == doctest::Approx(ib.positions[i].y));
    CHECK(ia.positions[i].z == doctest::Approx(ib.positions[i].z));
  }
}

TEST_CASE("UNIT runtime: viewpoint far distance produces equivalent culling hints") {
  for (const std::string kind : {"Viewpoint", "OrthoViewpoint"}) {
    CAPTURE(kind);
    auto make = [&](bool altered) {
      const std::string head = altered ?
        "<head><unit category='length' name='cm' conversionFactor='0.01'/></head>" : "";
      return RuntimeSession::create(x3d::codec::parseDocument(
        "<X3D profile='Full' version='4.0'>" + head + "<Scene><" + kind +
        " DEF='V' position='0 0 0' nearDistance='" + (altered ? "100" : "1") +
        "' farDistance='" + (altered ? "500" : "5") + "'/>"
        "<Transform translation='0 0 " + (altered ? std::string("-400") : "-4") +
        "'><Shape><Box/></Shape></Transform><Transform translation='0 0 " +
        (altered ? std::string("-600") : "-6") + "'><Shape><Box/></Shape></Transform></Scene></X3D>"));
    };
    auto initial = make(false), altered = make(true);
    const auto a = initial->fullSnapshot(), b = altered->fullSnapshot();
    REQUIRE(a.added.size() == 2); REQUIRE(b.added.size() == 2);
    CHECK_FALSE(initial->extractor().item(a.added[0]).beyondVisibilityLimit);
    CHECK(initial->extractor().item(a.added[1]).beyondVisibilityLimit);
    for (std::size_t i = 0; i < a.added.size(); ++i)
      CHECK(initial->extractor().item(a.added[i]).beyondVisibilityLimit ==
            altered->extractor().item(b.added[i]).beyondVisibilityLimit);
    const auto viewpoint = altered->scene().resolve("V");
    CHECK(std::any_cast<float>(findField(*viewpoint, "nearDistance")->get(*viewpoint)) == 1);
    CHECK(std::any_cast<float>(findField(*viewpoint, "farDistance")->get(*viewpoint)) == 5);
  }
}

TEST_CASE("UNIT runtime: TextureTransform angle converts but UV dimensions do not") {
  auto doc = x3d::codec::parseDocument(R"(<X3D version='4.0'><head>
<unit category='angle' name='degree' conversionFactor='0.017453292519943295'/>
<unit category='length' name='centimetre' conversionFactor='0.01'/>
</head><Scene><Shape><Appearance><TextureTransform DEF='UV' rotation='90'
center='0.25 0.5' translation='0.4 0.7' scale='2 3'/></Appearance><Box/></Shape>
</Scene></X3D>)");
  auto uv = std::dynamic_pointer_cast<x3d::nodes::TextureTransform>(doc.scene.resolve("UV"));
  REQUIRE(uv);
  CHECK(uv->getRotation() == doctest::Approx(90)); // authoring representation
  auto session = RuntimeSession::create(std::move(doc));
  CHECK(uv->getRotation() == doctest::Approx(1.5707963267948966));
  CHECK(uv->getCenter().x == doctest::Approx(0.25));
  CHECK(uv->getCenter().y == doctest::Approx(0.5));
  CHECK(uv->getTranslation().x == doctest::Approx(0.4));
  CHECK(uv->getTranslation().y == doctest::Approx(0.7));
  CHECK(uv->getScale().x == doctest::Approx(2));
  CHECK(uv->getScale().y == doctest::Approx(3));
  // A repeated runtime entry must not apply the authored factor a second time.
  normalizeRuntimeUnits(session->scene());
  CHECK(uv->getRotation() == doctest::Approx(1.5707963267948966));
  uv->setRotation(0.3f); // host writes already use radians
  normalizeRuntimeUnits(session->scene());
  CHECK(uv->getRotation() == doctest::Approx(0.3));
}

TEST_CASE("UNIT runtime: TextureTransform IS angle and built-in default") {
  auto doc = x3d::codec::parseDocument(R"(<X3D version='4.0'><head>
<unit category='angle' name='degree' conversionFactor='0.017453292519943295'/>
</head><Scene><ProtoDeclare name='UVRotation'><ProtoInterface>
<field name='angle' type='SFFloat' accessType='inputOutput' value='45'/>
</ProtoInterface><ProtoBody><TextureTransform><IS>
<connect nodeField='rotation' protoField='angle'/>
</IS></TextureTransform></ProtoBody></ProtoDeclare>
<Shape><Appearance><ProtoInstance name='UVRotation' DEF='UV' containerField='textureTransform'>
<fieldValue name='angle' value='90'/></ProtoInstance></Appearance><Box/></Shape>
<Shape><Appearance><TextureTransform DEF='Default'/></Appearance><Box/></Shape>
</Scene></X3D>)");
  auto uv = std::dynamic_pointer_cast<x3d::nodes::TextureTransform>(doc.scene.resolve("UV"));
  auto defaults = std::dynamic_pointer_cast<x3d::nodes::TextureTransform>(doc.scene.resolve("Default"));
  REQUIRE(uv); REQUIRE(defaults);
  auto session = RuntimeSession::create(std::move(doc));
  CHECK(uv->getRotation() == doctest::Approx(1.5707963267948966));
  CHECK(defaults->getRotation() == doctest::Approx(0));
}

TEST_CASE("UNIT runtime: Background angle fields use radians") {
  auto doc = x3d::codec::parseDocument(R"(<X3D version='4.0'><head>
<unit category='angle' name='degree' conversionFactor='0.017453292519943295'/>
</head><Scene><Background DEF='BG' skyAngle='90' skyColor='1 0 0 0 0 1'
groundAngle='45' groundColor='0 1 0 1 1 0'/></Scene></X3D>)");
  auto bg = doc.scene.resolve("BG");
  REQUIRE(bg);
  auto session = RuntimeSession::create(std::move(doc));
  CHECK(geombounds::getField<MFFloat>(*bg, "skyAngle", {}).at(0) ==
        doctest::Approx(1.5707963267948966));
  CHECK(geombounds::getField<MFFloat>(*bg, "groundAngle", {}).at(0) ==
        doctest::Approx(0.7853981633974483));
  normalizeRuntimeUnits(session->scene());
  CHECK(geombounds::getField<MFFloat>(*bg, "skyAngle", {}).at(0) ==
        doctest::Approx(1.5707963267948966));
}

TEST_CASE("UNIT runtime: Interactive-profile bounds, sensor and light fields") {
  auto doc = x3d::codec::parseDocument(R"(<X3D profile='Interactive' version='4.0'><head>
<unit category='length' name='cm' conversionFactor='0.01'/>
<unit category='angle' name='degree' conversionFactor='0.017453292519943295'/>
</head><Scene>
<Group DEF='G' bboxCenter='100 0 0' bboxSize='200 400 600'/>
<Switch DEF='Unset' bboxCenter='0 0 0' bboxSize='-1 -1 -1'/>
<ProximitySensor DEF='Unbounded' size='-1 -1 -1'/>
<Anchor DEF='A' bboxSize='100 100 100'/>
<Shape DEF='S' bboxCenter='0 50 0'><Box/></Shape>
<Transform bboxCenter='10 0 0'><PlaneSensor DEF='P' axisRotation='0 1 0 90'
  minPosition='-100 -100' maxPosition='100 100' offset='50 0 0'/></Transform>
<PointLight DEF='L' location='100 0 0' radius='1000' attenuation='1 2 4'/>
<SpotLight DEF='Spot' attenuation='0 1 0' beamWidth='45' cutOffAngle='90'/>
</Scene></X3D>)");
  auto session = RuntimeSession::create(std::move(doc));
  auto get = [&](const char *def, const char *field) {
    auto n = session->scene().resolve(def);
    REQUIRE(n);
    return findField(*n, field)->get(*n);
  };
  auto vec = [&](const char *def, const char *field) {
    return std::any_cast<SFVec3f>(get(def, field));
  };
  CHECK(vec("G", "bboxCenter").x == doctest::Approx(1));
  CHECK(vec("G", "bboxSize").z == doctest::Approx(6));
  // -1 -1 -1 means "not specified", not a length.
  CHECK(vec("Unset", "bboxSize").x == -1);
  CHECK(vec("Unbounded", "size").x == -1);
  CHECK(vec("A", "bboxSize").y == doctest::Approx(1));
  CHECK(vec("S", "bboxCenter").y == doctest::Approx(0.5));
  CHECK(std::any_cast<SFRotation>(get("P", "axisRotation")).angle ==
        doctest::Approx(1.5707963267948966));
  CHECK(std::any_cast<SFVec2f>(get("P", "maxPosition")).x == doctest::Approx(1));
  CHECK(vec("P", "offset").x == doctest::Approx(0.5));
  CHECK(vec("L", "location").x == doctest::Approx(1));
  CHECK(std::any_cast<SFFloat>(get("L", "radius")) == doctest::Approx(10));
  // 1/(a0 + a1 r + a2 r^2) at the same physical distance: a1 per cm becomes
  // per metre (x100), a2 per cm^2 becomes per m^2 (x10000).
  const auto a = vec("L", "attenuation");
  CHECK(a.x == doctest::Approx(1));
  CHECK(a.y == doctest::Approx(200));
  CHECK(a.z == doctest::Approx(40000));
  CHECK(vec("Spot", "attenuation").y == doctest::Approx(100));
  CHECK(std::any_cast<SFFloat>(get("Spot", "cutOffAngle")) ==
        doctest::Approx(1.5707963267948966));
  // Idempotent: a second normalization leaves runtime values alone.
  normalizeRuntimeUnits(session->scene());
  CHECK(vec("L", "attenuation").z == doctest::Approx(40000));
  CHECK(vec("G", "bboxSize").z == doctest::Approx(6));
}

TEST_SUITE_END();
