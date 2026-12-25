#include "BrowserState.hpp"
#include "RuntimeSession.hpp"
#include "doctest/doctest.h"
#include "X3DParse.hpp"
#include "x3d/nodes/Coordinate.hpp"
#include "x3d/nodes/IndexedFaceSet.hpp"

#include <algorithm>
#include <any>
#include <memory>
#include <string>
#include <utility>
#include <vector>

using namespace x3d::runtime;
using namespace x3d::runtime::extract;
using namespace x3d::core;

TEST_SUITE_BEGIN("runtime_session_rendering");

TEST_CASE("RuntimeSession shares frozen triangle normals across USE and texture bakes") {
  for (bool bake : {false, true}) {
    const std::string surface = bake
        ? "<Appearance><PixelTexture image='1 1 3 0xffffff'/>"
          "<TextureTransform translation='.5 0'/></Appearance>" : "";
    auto session = RuntimeSession::create(x3d::codec::parseDocument(
        "<X3D profile='Immersive' version='4.0'><Scene>"
        "<Shape><IndexedFaceSet DEF='G' creaseAngle='2' coordIndex='0 1 2 -1 0 3 1 -1'>"
        "<Coordinate point='0 0 0 1 0 0 0 1 0 0 0 1'/></IndexedFaceSet></Shape>"
        "<Transform translation='3 0 0'><Shape>" + surface +
        "<IndexedFaceSet USE='G'/></Shape></Transform></Scene></X3D>"));
    const auto snapshot = session->fullSnapshot();
    REQUIRE(snapshot.added.size() == 2);
    auto geometry = std::dynamic_pointer_cast<x3d::nodes::IndexedFaceSet>(session->scene().resolve("G"));
    REQUIRE(geometry);
    geometry->setCreaseAngleUnchecked(0);
    auto &ex = session->extractor();
    const auto second = ex.item(snapshot.added.back()).mesh;
    const auto first = ex.item(snapshot.added.front()).mesh;
    REQUIRE(first->normals.size() == 6);
    CHECK(first->normals[0].y == doctest::Approx(0.70710678f));
    CHECK(first->normals == second->normals);
    CHECK((first != second) == bake);
    CHECK(second->texcoords[0].x == (bake ? 0.5f : 0.0f));
    const auto next = session->fullSnapshot();
    REQUIRE(next.added.size() == 2);
    CHECK(ex.item(next.added.front()).mesh->normals[0].y == 0);
    CHECK(first->normals[0].y == doctest::Approx(0.70710678f));
  }
}

TEST_CASE("RuntimeSession derives normals and both UV streams from frozen triangle positions") {
  auto session = RuntimeSession::create(x3d::codec::parseDocument(R"(<X3D profile="Immersive" version="4.0">
    <Scene><Shape><IndexedFaceSet DEF="Faces" ccw="false" creaseAngle="2"
        coordIndex="0 1 2 -1 0 3 1 -1 0 2 3 -1 1 3 2 -1 0 0 0 -1 1 1 1">
      <Coordinate DEF="Points" point="0 0 0 2 0 0 0 3 0 0 0 1"/>
    </IndexedFaceSet></Shape></Scene></X3D>)"));
  auto faces = session->scene().resolve("Faces");
  auto points = std::dynamic_pointer_cast<x3d::nodes::Coordinate>(session->scene().resolve("Points"));
  REQUIRE(faces);
  REQUIRE(points);
  const auto &projection = session->context().geoProjection();
  const auto expected = buildLocalMesh(faces.get(), projection);
  REQUIRE(expected.normals.size() == 18);
  REQUIRE(expected.texcoords.size() == 18);

  float crease = 0;
  const auto pending = mesh_detail::buildMesh(faces.get(), projection, {}, nullptr, &crease);
  REQUIRE(crease == 2);
  CHECK(pending.normals.empty());
  CHECK(pending.texcoords.empty());
  REQUIRE(pending.texcoordSets.size() == 1);
  CHECK(pending.texcoordSets.front().empty());

  const auto snapshot = session->fullSnapshot();
  REQUIRE(snapshot.added.size() == 1);
  points->setPoint(MFVec3f{});
  const auto mesh = session->extractor().item(snapshot.added.front()).mesh;
  CHECK(mesh->positions == expected.positions);
  CHECK(mesh->hasNormals);
  CHECK(mesh->normals == expected.normals);
  CHECK(mesh->texcoords == expected.texcoords);
  CHECK(mesh->texcoordSets == expected.texcoordSets);
}

TEST_CASE("RuntimeSession keeps material dependencies local to each Inline instance") {
  const InlineResolver resolver = [](const auto &, const auto &) {
    auto doc = x3d::codec::parseDocument(R"(<X3D profile="Interchange" version="4.0"><Scene>
      <Shape><Appearance><Material DEF="Paint" diffuseColor="1 0 0"/></Appearance><Box/></Shape>
      </Scene></X3D>)");
    return std::make_shared<Scene>(std::move(doc.scene));
  };
  auto session = RuntimeSession::create(x3d::codec::parseDocument(
      R"(<X3D profile="Immersive" version="4.0"><Scene>
        <Inline DEF="One" url='"child.x3d"'/><Inline url='"child.x3d"'/>
        </Scene></X3D>)", x3d::codec::Encoding::XML, "", {}, resolver));
  const auto snapshot = session->fullSnapshot();
  REQUIRE(snapshot.added.size() == 2);
  auto &scene = session->scene();
  auto paint = scene.expandedInlineScenes.at(scene.resolve("One"))->resolve("Paint");
  REQUIRE(paint);
  session->context().postEvent(paint.get(), "set_diffuseColor", SFColor{0, 1, 0});
  session->tick(0);
  CHECK(session->delta().updatedMaterial == std::vector<RenderItemId>{snapshot.added[0]});
  auto &ex = session->extractor();
  CHECK(ex.item(snapshot.added[0]).material.phong.diffuse.g == 1);
  CHECK(ex.item(snapshot.added[1]).material.phong.diffuse.r == 1);
}

TEST_CASE("RuntimeSession routes optional presentation fields without a rendering consumer") {
  const auto doc = x3d::codec::parseDocument(R"(<X3D profile="CADInterchange" version="4.0"><Scene>
    <NavigationInfo DEF="Navigation"/>
    <Shape><Appearance DEF="Source"><FillProperties DEF="Fill"/></Appearance></Shape>
    <Shape><Appearance DEF="Target"><Material DEF="Readout"/><FillProperties USE="Fill"/></Appearance></Shape>
    <ROUTE fromNode="Navigation" fromField="speed_changed" toNode="Readout" toField="set_shininess"/>
    <ROUTE fromNode="Source" fromField="fillProperties_changed" toNode="Target" toField="set_fillProperties"/>
  </Scene></X3D>)");
  auto session = RuntimeSession::create(doc);
  REQUIRE(session->routes().routesAdded == 2);
  auto &ctx = session->context();
  const auto nav = session->scene().resolve("Navigation");
  const auto source = session->scene().resolve("Source");
  const auto target = session->scene().resolve("Target");
  const auto fill = session->scene().resolve("Fill");
  const auto readout = session->scene().resolve("Readout");
  REQUIRE(nav);
  REQUIRE(source);
  REQUIRE(target);
  REQUIRE(fill);
  REQUIRE(readout);

  std::vector<SFFloat> speedEvents;
  std::vector<SFNode> fillEvents;
  ctx.observe(nav.get(), "speed", [&](const X3DExecutionContext::FieldEvent &event) {
    speedEvents.push_back(std::any_cast<SFFloat>(event.value));
  });
  ctx.observe(source.get(), "fillProperties", [&](const X3DExecutionContext::FieldEvent &event) {
    fillEvents.push_back(std::any_cast<SFNode>(event.value));
  });
  ctx.postEvent(nav.get(), "set_speed", SFFloat{0.25f});
  ctx.postEvent(source.get(), "set_fillProperties", SFNode{});
  session->tick(1);

  CHECK(speedEvents == std::vector<SFFloat>{0.25f});
  CHECK(fillEvents == std::vector<SFNode>{SFNode{}});
  CHECK(std::any_cast<SFFloat>(findField(*readout, "shininess")->get(*readout)) == 0.25f);
  const auto *property = findField(*target, "fillProperties");
  REQUIRE(property);
  CHECK_FALSE(std::any_cast<SFNode>(property->get(*target)));

  ctx.postEvent(source.get(), "set_fillProperties", fill);
  session->tick(2);
  CHECK(fillEvents == std::vector<SFNode>{SFNode{}, fill});
  CHECK(std::any_cast<SFNode>(property->get(*target)) == fill);
}

TEST_CASE("Interchange: live texture transforms update baked UVs") {
  auto session = RuntimeSession::create(x3d::codec::parseDocument(R"(
<X3D profile='Interchange' version='4.0'><Scene><Shape><Appearance>
<PixelTexture image='1 1 3 0xffffff'/><TextureTransform DEF='UV'/></Appearance>
<IndexedFaceSet coordIndex='0 1 2 -1'><Coordinate point='0 0 0 1 0 0 0 1 0'/>
<MultiTextureCoordinate><TextureCoordinate DEF='TC' point='0 0 1 0 0 1'/></MultiTextureCoordinate>
</IndexedFaceSet></Shape></Scene></X3D>)"));
  session->fullSnapshot();
  auto uv = session->scene().resolve("UV");
  REQUIRE(session->context().writeField(uv.get(), "translation",
                                        std::any(SFVec2f{0.5f, 0})) ==
          FieldWriteResult::Ok);
  session->tick(0);
  auto delta = session->delta();
  CHECK(delta.updatedGeometry.size() == 1);
  CHECK(session->extractor().item(0).mesh->texcoords.front().x ==
        doctest::Approx(0.5f));
  auto tc = session->scene().resolve("TC");
  REQUIRE(
      session->context().writeField(
          tc.get(), "point", std::any(MFVec2f{{0.25f, 0}, {1, 0}, {0, 1}})) ==
      FieldWriteResult::Ok);
  session->tick(1);
  delta = session->delta();
  CHECK(delta.updatedGeometry.size() == 1);
  CHECK(session->extractor().item(0).mesh->texcoords.front().x ==
        doctest::Approx(0.75f));
}

TEST_CASE("Interchange: nested coordinate generator edits refresh material "
          "descriptors") {
  auto session = RuntimeSession::create(x3d::codec::parseDocument(R"(
<X3D profile='Interchange' version='4.0'><Scene><Shape><Appearance>
<PixelTexture image='1 1 3 0xffffff'/><TextureTransform DEF='UV'/></Appearance>
<IndexedFaceSet coordIndex='0 1 2 -1'><Coordinate point='0 0 0 1 0 0 0 1 0'/>
<MultiTextureCoordinate><TextureCoordinateGenerator DEF='GEN' mode='NOISE' parameter='1 1 1 0 0 0'/></MultiTextureCoordinate>
</IndexedFaceSet></Shape></Scene></X3D>)"));
  session->fullSnapshot();
  auto gen = session->scene().resolve("GEN");
  REQUIRE(session->context().writeField(gen.get(), "parameter",
                                        std::any(MFFloat{2, 3, 4, 5, 6, 7})) ==
          FieldWriteResult::Ok);
  session->tick(0);
  auto delta = session->delta();
  CHECK(delta.updatedMaterial.size() == 1);
  CHECK(session->extractor()
            .item(0)
            .material.textures.front()
            .texCoordGen.parameter == MFFloat{2, 3, 4, 5, 6, 7});
  auto uv = session->scene().resolve("UV");
  REQUIRE(session->context().writeField(uv.get(), "translation",
                                        std::any(SFVec2f{0.5f, 0})) ==
          FieldWriteResult::Ok);
  session->tick(1);
  delta = session->delta();
  CHECK(delta.updatedMaterial.size() == 1);
  CHECK(session->extractor()
            .item(0)
            .material.textures.front()
            .generatedTransform.translationS == doctest::Approx(0.5f));
}

TEST_CASE("RuntimeSession uses the extraction weight mode for trimmed picks "
          "and collisions") {
  const char *xml = R"(<X3D profile='Full' version='4.0'><Scene><Shape>
    <NurbsTrimmedSurface uOrder='2' vOrder='2' uDimension='2' vDimension='2' weight='2 2 2 2'>
      <Coordinate containerField='controlPoint' point='0 0 0, 1 0 0, 0 1 0, 1 1 0'/>
      <Contour2D><ContourPolyline2D controlPoint='0 0, 1 0, 1 1, 0 0'/></Contour2D>
    </NurbsTrimmedSurface></Shape></Scene></X3D>)";
  SessionOptions options;
  options.meshOptions.nurbsWeightMode = nurbs::NurbsWeightMode::Euclidean;
  auto session = RuntimeSession::create(
      x3d::codec::parseDocument(xml, x3d::codec::Encoding::XML), options);
  REQUIRE(session->fullSnapshot().added.size() == 1);
  CHECK(session->extractor().sceneWorldBounds().max == SFVec3f{1, 1, 0});
  const Ray ray{{0.75f, 0.25f, 1}, {0, 0, -1}};
  const auto hit = session->context().pick(ray);
  REQUIRE(hit.hit);
  CHECK(hit.texCoord == SFVec2f{0.75f, 0.25f});
  CHECK(session->context().collide(ray, 2).hit);
}

TEST_CASE("RuntimeSession: Inline visible hides and shows the loaded content") {
  const std::string childText = R"(<X3D profile='Interchange' version='4.0'><Scene>
    <Shape><Box/></Shape></Scene></X3D>)";
  InlineResolver inl = [&](const std::vector<std::string> &, const std::string &) {
    return std::make_shared<Scene>(x3d::codec::parseDocument(childText).scene);
  };
  auto doc = x3d::codec::parseDocument(R"(<X3D profile='Interchange' version='4.0'><Scene>
    <Inline DEF='Content' url='"memory"' visible='false'/></Scene></X3D>)",
    x3d::codec::Encoding::XML, "", x3d::codec::localFileProtoResolver, inl);
  SessionOptions options; options.inlineResolver = inl;
  auto s = RuntimeSession::create(std::move(doc), options);
  // §9.4.2: authored visible FALSE keeps the loaded content out of the feed.
  CHECK(s->fullSnapshot().added.empty());
  X3DNode *content = s->scene().resolve("Content").get();
  REQUIRE(s->context().writeField(content, "visible", true) == FieldWriteResult::Ok);
  s->tick(0); s->tick(0.1);
  CHECK(s->fullSnapshot().added.size() == 1);
  REQUIRE(s->context().writeField(content, "visible", false) == FieldWriteResult::Ok);
  s->tick(0.2); s->tick(0.3);
  CHECK(s->fullSnapshot().added.empty());
}

TEST_CASE("RuntimeSession: hidden Group and Inline keep collision, sensing and animation") {
  const std::string childText = R"(<X3D profile='Full' version='4.0'><Scene>
    <Collision DEF='Wall'><Shape><Box/></Shape></Collision>
    <ProximitySensor DEF='Region' size='20 20 20'/>
    <TimeSensor DEF='Clock' cycleInterval='2' loop='true'/>
    <PositionInterpolator DEF='Motion' key='0 1' keyValue='0 0 0  4 0 0'/>
    <Transform DEF='Mover'/>
    <ROUTE fromNode='Clock' fromField='fraction_changed' toNode='Motion' toField='set_fraction'/>
    <ROUTE fromNode='Motion' fromField='value_changed' toNode='Mover' toField='translation'/>
    <EXPORT localDEF='Region'/><EXPORT localDEF='Mover'/>
  </Scene></X3D>)";
  InlineResolver inl = [&](const std::vector<std::string> &, const std::string &) {
    return std::make_shared<Scene>(x3d::codec::parseDocument(childText).scene);
  };
  for (const char *hiddenName : {"Group", "Content"}) {
    CAPTURE(hiddenName);
    auto doc = x3d::codec::parseDocument(R"(<X3D profile='Full' version='4.0'><Scene>
      <Viewpoint DEF='View' position='0 0 5'/>
      <Group DEF='Group'><Inline DEF='Content' url='"memory"'/></Group>
      <IMPORT inlineDEF='Content' importedDEF='Region'/>
      <IMPORT inlineDEF='Content' importedDEF='Mover'/>
    </Scene></X3D>)", x3d::codec::Encoding::XML, "", x3d::codec::localFileProtoResolver, inl);
    SessionOptions options;
    options.inlineResolver = inl;
    auto s = RuntimeSession::create(std::move(doc), options);
    s->tick(0);
    REQUIRE(s->fullSnapshot().added.size() == 1);
    const auto hidden = s->scene().resolve(hiddenName);
    const auto region = s->scene().resolve("Region");
    const auto mover = s->scene().resolve("Mover");
    REQUIRE(hidden);
    REQUIRE(region);
    REQUIRE(mover);
    const auto view = s->scene().resolve("View");
    REQUIRE(view);
    REQUIRE(s->context().writeField(hidden.get(), "visible", false) == FieldWriteResult::Ok);
    REQUIRE(s->context().writeField(view.get(), "position", SFVec3f{0, 0, 6}) ==
            FieldWriteResult::Ok);
    s->tick(0.5);
    CHECK(s->delta().removed.size() == 1);

    std::vector<X3DNode *> collided;
    const auto hit = s->context().collide(Ray{{0, 0, 5}, {0, 0, -1}}, 10, &collided);
    REQUIRE(hit.hit);
    CHECK(hit.distance == doctest::Approx(4));
    REQUIRE(collided.size() == 1);
    CHECK(collided.front()->nodeTypeName() == "Collision");
    CHECK(std::any_cast<SFBool>(findField(*region, "isActive")->get(*region)));
    CHECK(std::any_cast<SFVec3f>(findField(*region, "position_changed")->get(*region)).z ==
          doctest::Approx(6));
    CHECK(std::any_cast<SFVec3f>(findField(*mover, "translation")->get(*mover)).x ==
          doctest::Approx(1));
    REQUIRE(s->context().writeField(view.get(), "position", SFVec3f{0, 0, 15}) ==
            FieldWriteResult::Ok);
    s->tick(1);
    CHECK(s->delta().added.empty());
    CHECK_FALSE(std::any_cast<SFBool>(findField(*region, "isActive")->get(*region)));
    CHECK(std::any_cast<SFVec3f>(findField(*mover, "translation")->get(*mover)).x ==
          doctest::Approx(2));
  }
}

TEST_CASE("RuntimeSession: a set_ input replaces its initializeOnly field and rebuilds the mesh") {
  auto s = RuntimeSession::create(x3d::codec::parseDocument(
    R"(<X3D profile='Interchange' version='4.0'><Scene><Shape>
    <Extrusion DEF='Bar' spine='0 0 0 0 1 0'/></Shape></Scene></X3D>)"));
  const auto first = s->fullSnapshot();
  REQUIRE(first.added.size() == 1);
  const auto height = [&]() {
    float top = 0;
    for (const auto &p : s->extractor().item(first.added.front()).mesh->positions)
      top = std::max(top, p.y);
    return top;
  };
  CHECK(height() == doctest::Approx(1));
  // §13.3.5: set_spine is an inputOnly field beside the initializeOnly spine.
  X3DNode *bar = s->scene().resolve("Bar").get();
  s->context().postEvent(bar, "set_spine", std::any(MFVec3f{{0, 0, 0}, {0, 4, 0}}));
  s->tick(0); s->delta();
  CHECK(height() == doctest::Approx(4));
  CHECK(std::any_cast<MFVec3f>(findField(*bar, "spine")->get(*bar)).back().y == 4);
}

TEST_CASE("PrimitiveQuality rebuilds the Sphere, Cone and Cylinder meshes of a running scene") {
  auto session = RuntimeSession::create(x3d::codec::parseDocument(R"(<X3D profile="Immersive" version="4.0"><Scene>
    <Shape><Sphere DEF="S"/></Shape>
    <Transform translation="3 0 0"><Shape><Sphere USE="S"/></Shape></Transform>
    <Shape><Cone/></Shape><Shape><Cylinder/></Shape><Shape><Box/></Shape>
    <Switch DEF="W" whichChoice="0"><Shape><Sphere radius="2"/></Shape></Switch>
  </Scene></X3D>)"));
  auto &browser = session->context().browser();
  auto &ex = session->extractor();
  auto ids = session->fullSnapshot().added;
  REQUIRE(ids.size() == 6);
  const auto sizes = [&] {
    std::vector<std::size_t> out;
    for (const auto id : ids) out.push_back(ex.item(id).mesh->positions.size());
    return out;
  };
  const auto medium = sizes();
  CHECK(medium[0] == medium[1]);
  CHECK(browser.option("PrimitiveQuality") == "Medium");
  CHECK(session->delta().updatedGeometry.empty());

  // The next delta names every one of them, in the same tick too.
  REQUIRE(browser.setOption("PrimitiveQuality", "low"));
  auto delta = session->delta();
  CHECK_FALSE(delta.replacement);
  CHECK(delta.updatedGeometry.size() == 5);
  CHECK(session->delta().updatedGeometry.empty());
  const auto low = sizes();
  for (const std::size_t i : {0, 1, 2, 3, 5}) CHECK(low[i] < medium[i]);
  CHECK(low[4] == medium[4]);

  session->tick(1);
  REQUIRE(browser.setOption("PrimitiveQuality", "High"));
  CHECK(session->delta().updatedGeometry.size() == 5);
  const auto high = sizes();
  for (const std::size_t i : {0, 1, 2, 3, 5}) CHECK(high[i] > medium[i]);
  CHECK(high[4] == medium[4]);

  // A Sphere that is switched off meanwhile comes back at the quality of now.
  auto choice = session->scene().resolve("W");
  REQUIRE(choice);
  session->context().postEvent(choice.get(), "whichChoice", SFInt32{-1});
  session->tick(2);
  CHECK(session->delta().removed.size() == 1);
  REQUIRE(browser.setOption("PrimitiveQuality", "Medium"));
  CHECK(session->delta().updatedGeometry.size() == 4);
  session->context().postEvent(choice.get(), "whichChoice", SFInt32{0});
  session->tick(3);
  delta = session->delta();
  REQUIRE(delta.added.size() == 1);
  ids[5] = delta.added[0];
  CHECK(sizes() == medium);

  // A snapshot takes it up as well.
  REQUIRE(browser.setOption("PrimitiveQuality", "Low"));
  ids = session->fullSnapshot().added;
  CHECK(sizes() == low);
  CHECK(session->delta().updatedGeometry.empty());
}

TEST_CASE("PrimitiveQuality scales the tessellation the host chose, within limits") {
  BrowserState browser;
  CHECK(browser.primitiveFaces(24) == 24);
  REQUIRE(browser.setOption("PrimitiveQuality", "Low"));
  CHECK(browser.primitiveFaces(24) == 12);
  CHECK(browser.primitiveFaces(8) == 6);
  CHECK(browser.primitiveFaces(3) == 3);
  REQUIRE(browser.setOption("PrimitiveQuality", "High"));
  CHECK(browser.primitiveFaces(24) == 48);
  CHECK(browser.primitiveFaces(3000) == 4096);
  CHECK(browser.primitiveFaces(5000) == 5000);
  CHECK(browser.primitiveFaces(2147483647) == 2147483647);
}

TEST_SUITE_END();
