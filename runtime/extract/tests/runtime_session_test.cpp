#include "RuntimeSession.hpp"

#include "X3DParse.hpp"
#include "AssetDocumentResolvers.hpp"
#include "FieldValueIO.hpp"
#include "UnitConversion.hpp"
#include "Validate.hpp"
#include "XmlWriter.hpp"
#include "../../physics/PhysicsSystem.hpp"
#include "x3d/nodes/Coordinate.hpp"
#include "x3d/nodes/DirectionalLight.hpp"
#include "x3d/nodes/GeoLOD.hpp"
#include "x3d/nodes/Group.hpp"
#include "x3d/nodes/HAnimHumanoid.hpp"
#include "x3d/nodes/HAnimJoint.hpp"
#include "x3d/nodes/HAnimSite.hpp"
#include "x3d/nodes/IndexedFaceSet.hpp"
#include "x3d/nodes/LoadSensor.hpp"
#include "x3d/nodes/TextureTransform.hpp"
#include "x3d/nodes/Transform.hpp"
#include "doctest/doctest.h"

#include <algorithm>
#include <array>
#include <initializer_list>
#include <map>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include "InlineExpand.hpp"

using namespace x3d::runtime;
using namespace x3d::runtime::extract;
using namespace x3d::core;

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

TEST_CASE("RuntimeSession mounts independent Inline trees with live bindings and child routes") {
  struct Observer : System {
    void attach(X3DNode *node, X3DExecutionContext &) override {
      if (node->getDEF() == "Leaf") ++leaves;
    }
    int leaves = 0;
  };
  for (bool deferred : {false, true}) {
    CAPTURE(deferred);
    bool ready = !deferred;
    const InlineResolver resolve = [&](const auto &urls, const auto &) {
      if (!ready) throw InlinePendingError(urls.at(0));
      auto child = x3d::codec::parseDocument(R"(<X3D profile="Full" version="4.0"><Scene>
        <Viewpoint DEF="Eye"/>
        <Transform DEF="Frame" translation="2 0 0"><Shape><Box DEF="Leaf"/></Shape></Transform>
        <TimeSensor DEF="Clock" loop="true" cycleInterval="4"/>
        <PositionInterpolator DEF="Move" key="0 1" keyValue="2 0 0 6 0 0"/>
        <ROUTE fromNode="Clock" fromField="fraction_changed" toNode="Move" toField="set_fraction"/>
        <ROUTE fromNode="Move" fromField="value_changed" toNode="Frame" toField="set_translation"/>
        </Scene></X3D>)");
      return std::make_shared<Scene>(std::move(child.scene));
    };
    auto doc = x3d::codec::parseDocument(R"(<X3D profile="Full" version="4.0"><Scene>
      <Transform translation="10 0 0"><Inline DEF="One" url='"child"'/></Transform>
      <Inline DEF="Two" url='"child"'/><Viewpoint DEF="Home"/>
      </Scene></X3D>)", x3d::codec::Encoding::XML, "", {}, resolve);
    auto observer = std::make_shared<Observer>();
    SessionOptions options;
    options.inlineResolver = resolve;
    options.systems.push_back(observer);
    auto session = RuntimeSession::create(std::move(doc), std::move(options));
    auto &scene = session->scene();
    auto &ctx = session->context();
    auto one = scene.resolve("One");
    auto two = scene.resolve("Two");
    auto home = scene.resolve("Home");
    REQUIRE(one);
    REQUIRE(two);
    REQUIRE(home);
    CHECK(ctx.boundViewpoint() == home.get());
    CHECK(session->fullSnapshot().added.size() == (deferred ? 0 : 2));
    ready = true;
    session->tick(0);
    CHECK(session->delta().added.size() == (deferred ? 2 : 0));
    REQUIRE(scene.expandedInlineScenes.size() == 2);
    auto first = scene.expandedInlineScenes.at(one);
    auto second = scene.expandedInlineScenes.at(two);
    REQUIRE(first != second);
    auto frame = first->resolve("Frame");
    auto eye = first->resolve("Eye");
    REQUIRE(frame);
    REQUIRE(eye);
    CHECK_FALSE(scene.resolve("Frame"));
    CHECK(first->normalizedUnitFields.contains(frame, "translation"));
    CHECK_FALSE(scene.normalizedUnitFields.contains(frame, "translation"));
    CHECK(ctx.layerIndex().contains(frame.get()));
    CHECK(ctx.worldBounds(frame.get()).min.x == doctest::Approx(11));
    CHECK(ctx.graph().routeCount() == 4);
    CHECK(observer->leaves == 2);
    CHECK(ctx.boundViewpoint() == home.get());
    ctx.postEvent(eye.get(), "set_bind", SFBool(true));
    session->tick(1);
    CHECK(ctx.boundViewpoint() == eye.get());
    CHECK(ctx.worldBounds(frame.get()).min.x == doctest::Approx(12));
    ctx.postEvent(one.get(), "load", SFBool(false));
    session->tick(2);
    REQUIRE(scene.expandedInlineScenes.size() == 1);
    CHECK(ctx.graph().routeCount() == 2);
    CHECK(ctx.boundViewpoint() == home.get());
    CHECK_FALSE(ctx.sceneNodes().contains(frame.get()));
    ctx.postEvent(one.get(), "load", SFBool(true));
    session->tick(3);
    REQUIRE(scene.expandedInlineScenes.size() == 2);
    CHECK(scene.expandedInlineScenes.at(two) == second);
    CHECK(scene.expandedInlineScenes.at(one)->resolve("Frame") != frame);
    CHECK(ctx.graph().routeCount() == 4);
    CHECK(ctx.boundViewpoint() == home.get());
    CHECK(observer->leaves == 3);
  }
}

TEST_CASE("Late Inline edits preserve the host index and propagate through the mounting edge") {
  std::string world = R"(<X3D profile="Full" version="4.0"><Scene><Viewpoint DEF="Home"/>)";
  for (int i = 0; i < 64; ++i) world += "<Transform><Shape><Box/></Shape></Transform>";
  world += R"(<Transform DEF="Host" translation="10 0 0">
      <Group><Inline DEF="Site" url='"absent" "first"'/></Group>
    </Transform></Scene></X3D>)";
  bool ready = false;
  std::vector<std::string> requests;
  SessionOptions options;
  options.inlineResolver = [&](const auto &urls, const auto &) -> std::shared_ptr<Scene> {
    requests.push_back(urls.at(0));
    if (urls.front() == "absent") return nullptr;
    if (!ready) throw InlinePendingError(urls.front());
    const auto x = urls.front() == "first" ? "2" : "5";
    // Three roots take the bounds edge list beyond its inline storage.
    auto child = x3d::codec::parseDocument(
        std::string("<X3D profile='Full' version='4.0'><Scene><Viewpoint DEF='Eye'/><Group/>") +
        "<Transform DEF='Frame' translation='" + x + " 0 0'><Shape><Box DEF='Leaf'/></Shape>"
        "</Transform></Scene></X3D>");
    return std::make_shared<Scene>(std::move(child.scene));
  };
  auto session = RuntimeSession::create(x3d::codec::parseDocument(world), options);
  auto &scene = session->scene();
  auto &ctx = session->context();
  const auto host = scene.resolve("Host");
  const auto site = scene.resolve("Site");
  REQUIRE(host);
  REQUIRE(site);
  session->tick(0);
  REQUIRE(scene.pendingInlines.contains(site.get()));
  CHECK(ctx.localBounds(host.get()).empty);
  auto edit = [&](double t) {
    const auto before = TransformSystem::localMatrixCallCount();
    session->tick(t);
    // Even a single full transform pass would visit all 64 unrelated roots.
    CHECK(TransformSystem::localMatrixCallCount() - before < 64);
  };
  ready = true;
  edit(1);
  CHECK(requests == std::vector<std::string>{"absent", "first", "first"});
  REQUIRE(scene.expandedInlineScenes.contains(site));
  auto first = scene.expandedInlineScenes.at(site);
  auto frame = first->resolve("Frame");
  auto leaf = first->resolve("Leaf");
  auto eye = first->resolve("Eye");
  REQUIRE(frame);
  REQUIRE(leaf);
  REQUIRE(eye);
  CHECK(ctx.sceneNodeRef(leaf.get()) == leaf);
  CHECK(ctx.layerIndex().contains(leaf.get()));
  CHECK(ctx.localBounds(host.get()).max.x == 3);
  CHECK(ctx.worldBounds(leaf.get()).min.x == 11);
  ctx.postEvent(eye.get(), "set_bind", SFBool(true));
  ctx.postEvent(frame.get(), "translation", SFVec3f{4, 0, 0});
  session->tick(2);
  CHECK(ctx.boundViewpoint() == eye.get());
  CHECK(ctx.localBounds(host.get()).max.x == 5);
  ctx.postEvent(host.get(), "translation", SFVec3f{20, 0, 0});
  session->tick(3);
  CHECK(ctx.worldTransform(leaf.get()).transformPoint({}).x == 24);

  ctx.postEvent(site.get(), "url", MFString{"second"});
  edit(4);
  CHECK(requests.back() == "second");
  CHECK(ctx.boundViewpoint() == scene.resolve("Home").get());
  CHECK_FALSE(ctx.sceneNodeRef(leaf.get()));
  CHECK_FALSE(ctx.sceneNodes().contains(eye.get()));
  CHECK_FALSE(ctx.layerIndex().contains(leaf.get()));
  CHECK(ctx.localBounds(frame.get()).empty);
  CHECK(ctx.worldBounds(host.get()).max.x == 26);
  auto second = scene.expandedInlineScenes.at(site)->resolve("Frame");
  REQUIRE(second);
  CHECK(ctx.worldTransform(second.get()).transformPoint({}).x == 25);
  ctx.postEvent(site.get(), "load", SFBool(false));
  edit(5);
  CHECK(ctx.localBounds(host.get()).empty);
  CHECK_FALSE(ctx.sceneNodeRef(second.get()));
  ctx.postEvent(site.get(), "load", SFBool(true));
  edit(6);
  CHECK(ctx.worldBounds(host.get()).max.x == 26);

  // A subsequent structural diff materializes compact edges, including the
  // reloaded forest but no stale edges from either retired copy.
  auto current = scene.expandedInlineScenes.at(site)->resolve("Frame");
  REQUIRE(current);
  ctx.postEvent(current.get(), "children", MFNode{});
  session->tick(7);
  CHECK(ctx.localBounds(host.get()).empty);
  CHECK_FALSE(ctx.sceneNodeRef(leaf.get()));
}

TEST_CASE("Inline capture falls back for shared placements and simultaneous selection changes") {
  SessionOptions options;
  options.inlineResolver = [](const auto &, const auto &) {
    auto child = x3d::codec::parseDocument(R"(<X3D profile="Full" version="4.0"><Scene>
      <Transform DEF="Left" translation="-3 0 0"><Shape DEF="Both"><Box/></Shape></Transform>
      <Transform DEF="Right" translation="4 0 0"><Shape USE="Both"/></Transform>
      </Scene></X3D>)");
    return std::make_shared<Scene>(std::move(child.scene));
  };
  for (bool selected : {false, true}) {
    CAPTURE(selected);
    std::string body = R"(<Inline DEF="Site" url='"child"'/>)";
    if (selected) body = "<Switch DEF='Choice' whichChoice='-1'>" + body + "</Switch>";
    auto session = RuntimeSession::create(x3d::codec::parseDocument(
        "<X3D profile='Full' version='4.0'><Scene>" + body + "</Scene></X3D>"), options);
    auto &ctx = session->context();
    const auto site = session->scene().resolve("Site");
    REQUIRE(site);
    CHECK(session->fullSnapshot().added.empty());
    if (selected)
      ctx.postEvent(session->scene().resolve("Choice").get(), "whichChoice", SFInt32(0));
    session->tick(0);
    CHECK(session->delta().added.size() == 2);
    CHECK(ctx.localBounds(site.get()).min.x == -4);
    CHECK(ctx.localBounds(site.get()).max.x == 5);
    ctx.postEvent(site.get(), "load", SFBool(false));
    session->tick(1);
    CHECK(ctx.localBounds(site.get()).empty);
    CHECK(session->delta().removed.size() == 2);
  }
}

TEST_CASE("An Inline inherits a containing frame edited by its resolver") {
  auto doc = x3d::codec::parseDocument(R"(<X3D profile="Full" version="4.0"><Scene>
    <Transform DEF="Host"><Inline DEF="Site" url='"child"'/></Transform>
    </Scene></X3D>)");
  auto host = std::dynamic_pointer_cast<x3d::nodes::Transform>(doc.scene.resolve("Host"));
  REQUIRE(host);
  SessionOptions options;
  options.inlineResolver = [&](const auto &, const auto &) {
    host->setTranslation({7, 0, 0});
    auto child = x3d::codec::parseDocument(R"(<X3D profile="Full" version="4.0"><Scene>
      <Transform DEF="Child" translation="2 0 0"/>
      </Scene></X3D>)");
    return std::make_shared<Scene>(std::move(child.scene));
  };
  auto session = RuntimeSession::create(std::move(doc), options);
  session->tick(0);
  auto &scene = session->scene();
  const auto frame = scene.expandedInlineScenes.at(scene.resolve("Site"))->resolve("Child");
  REQUIRE(frame);
  CHECK(session->context().worldTransform(frame.get()).transformPoint({}).x == 9);
}

TEST_CASE("RuntimeSession initial membership ends at attachment, before live snapshot edits") {
  auto doc = x3d::codec::parseDocument(R"(<X3D profile="Immersive" version="4.0"><Scene>
    <Viewpoint DEF="View"/>
    <Transform DEF="Frame" translation="2 0 0"><Shape><Box DEF="Leaf"/></Shape></Transform>
    <ScreenGroup DEF="Screen"/>
    </Scene></X3D>)");
  auto session = RuntimeSession::create(std::move(doc));
  auto &scene = session->scene();
  auto &ctx = session->context();
  const auto frame = std::dynamic_pointer_cast<x3d::nodes::Transform>(scene.resolve("Frame"));
  REQUIRE(frame);
  CHECK(scene.normalizedUnitFields.contains(frame, "translation"));
  CHECK(ctx.boundViewpoint() == scene.resolve("View").get());
  CHECK(ctx.layerIndex().contains(scene.resolve("Leaf").get()));
  CHECK(ctx.layerIndex().hasScreenNodes());
  CHECK(ctx.worldBounds(frame.get()).min.x == 1);

  frame->setTranslation({7, 0, 0});
  scene.addRootNode(std::make_shared<x3d::nodes::DirectionalLight>());
  const auto snapshot = session->fullSnapshot();
  REQUIRE(snapshot.added.size() == 1);
  CHECK(session->extractor().item(snapshot.added.front()).worldTransform.m[12] == 7);
  CHECK(session->extractor().snapshotLights().size() == 1);
}

TEST_CASE("RuntimeSession uses the declared edition for programmatically authored HAnim") {
  auto human = std::make_shared<x3d::nodes::HAnimHumanoid>();
  auto joint = std::make_shared<x3d::nodes::HAnimJoint>();
  human->setSkeleton(MFNode{joint});
  X3DDocument doc;
  doc.version = "4.0";
  doc.scene.addRootNode(human);
  auto session = RuntimeSession::create(std::move(doc));
  const auto site = std::make_shared<x3d::nodes::HAnimSite>();
  CHECK(session->context().writeField(joint.get(), "children", MFNode{site}) == FieldWriteResult::Filtered);
  CHECK(joint->getChildren().empty());
}

TEST_CASE("validate reports HAnim joint placement after deferred EXTERNPROTO resolution") {
  using namespace x3d::codec;
  const auto library = parseDocument(R"(<X3D version="4.0" profile="Full"><Scene>
    <ProtoDeclare name="Part"><ProtoBody><HAnimJoint name="humanoid_root"/></ProtoBody></ProtoDeclare>
  </Scene></X3D>)", Encoding::XML);
  REQUIRE(library.scene.protoDeclarations.size() == 1);
  bool ready = false;
  const ProtoDeclarationResolver resolver = [&](const auto &, const auto &) {
    if (!ready) throw ProtoPendingError("library.x3d#Part");
    return library.scene.protoDeclarations.front();
  };
  auto doc = parseDocument(R"(<X3D version="4.0" profile="Full"><Scene>
    <ExternProtoDeclare name="Part" url='"library.x3d#Part"'/>
    <GeoLOD><ProtoInstance name="Part" DEF="LateJoint" containerField="rootNode"/></GeoLOD>
  </Scene></X3D>)", Encoding::XML, "", resolver);
  REQUIRE(doc.scene.pendingExternInstances.size() == 1);
  SessionOptions options;
  options.protoResolver = resolver;
  auto session = RuntimeSession::create(std::move(doc), options);
  const auto placementErrors = [&]() {
    return std::ranges::count_if(validate(session->document()).diagnostics, [](const auto &issue) {
      return issue.category == DiagnosticCategory::Syntax && issue.severity == DiagnosticSeverity::Error &&
             issue.message == "HAnimJoint must be a child of HAnimJoint or in HAnimHumanoid.skeleton";
    });
  };
  CHECK(placementErrors() == 0);
  ready = true;
  session->tick(1);
  CHECK(session->scene().pendingExternInstances.empty());
  const auto joint = session->scene().resolve("LateJoint");
  REQUIRE(joint);
  CHECK(joint->nodeTypeName() == "HAnimJoint");
  CHECK(placementErrors() == 1);
}

TEST_CASE("RuntimeSession: X3D 4.0 profiles resolve 50-byte authored identifiers") {
  std::string name;
  for (int i = 0; i < 25; ++i) name += "\xC3\xA9";
  for (const std::string profile : {"Core", "Interchange", "Interactive", "MPEG4Interactive",
                                    "Immersive", "CADInterchange", "MedicalInterchange", "Full"}) {
    CAPTURE(profile);
    auto doc = x3d::codec::parseDocument(
        "<X3D version='4.0' profile='" + profile + "'><head><component name='Core' level='2'/>"
        "<component name='Grouping' level='1'/><component name='Interpolation' level='1'/></head><Scene>"
        "<ProtoDeclare name='" + name + "'><ProtoInterface><field name='" + name +
        "' type='SFVec3f' accessType='inputOutput' value='0 0 0'/></ProtoInterface>"
        "<ProtoBody><Transform><IS><connect nodeField='translation' protoField='" + name +
        "'/></IS></Transform></ProtoBody></ProtoDeclare>"
        "<PositionInterpolator DEF='Source' key='0 1' keyValue='0 0 0 1 2 3'/>"
        "<ProtoInstance name='" + name + "' DEF='" + name +
        "'/><ROUTE fromNode='Source' fromField='value_changed' toNode='" + name +
        "' toField='set_" + name + "'/></Scene></X3D>");
    REQUIRE(validate(doc).valid());
    auto session = RuntimeSession::create(std::move(doc));
    REQUIRE(session->routes().routesAdded == 1);
    const auto instance = session->scene().resolve(name);
    REQUIRE(instance);
    const auto *translation = findField(*instance, "translation");
    REQUIRE(translation);
    const auto source = session->scene().resolve("Source");
    REQUIRE(source);
    session->context().postEvent(source.get(), "set_fraction", SFFloat{1});
    session->tick(1);
    CHECK(std::any_cast<SFVec3f>(translation->get(*instance)) == SFVec3f{1, 2, 3});
  }
}

TEST_CASE("RuntimeSession: host capability admission checks profile and component declarations") {
  const auto xml = [](const std::string &profile, const std::string &head = "") {
    return x3d::codec::parseDocument(
        "<X3D version='4.0' profile='" + profile + "'><head>" + head +
        "</head><Scene><WorldInfo DEF='Loaded'/></Scene></X3D>");
  };

  for (auto doc : {
      xml("Interchange"),
      x3d::codec::parseDocument("#X3D V4.0 utf8\nPROFILE Interchange\nDEF Loaded WorldInfo {}",
                                x3d::codec::Encoding::ClassicVRML),
      x3d::codec::parseDocument(R"({"X3D":{"@version":"4.0","@profile":"Interchange",
        "Scene":{"-children":[{"WorldInfo":{"@DEF":"Loaded"}}]}}})", x3d::codec::Encoding::JSON)}) {
    SessionOptions options;
    options.hostCapabilities = HostCapabilities{{{"Core", 1}}, {}};
    CHECK_THROWS_WITH_AS(RuntimeSession::create(doc, options), doctest::Contains("Geometry3D:2"),
                         std::invalid_argument);
    CHECK(RuntimeSession::create(doc)->scene().resolve("Loaded"));
    options.hostCapabilities->profiles.push_back(Profile::Interchange);
    CHECK(RuntimeSession::create(std::move(doc), options)->scene().resolve("Loaded"));
  }

  SessionOptions options;
  options.hostCapabilities = HostCapabilities{{{"Core", 1}, {"Sound", 1}}, {}};
  CHECK(RuntimeSession::create(xml("Core", "<component name='Sound' level='1'/>"), options));
  CHECK_THROWS_WITH_AS(RuntimeSession::create(xml("Core", "<component name='Sound' level='2'/>"), options),
                       doctest::Contains("Sound:2"), std::invalid_argument);
  options.hostCapabilities->components.push_back({"Sound", 3});
  CHECK(RuntimeSession::create(xml("Core", "<component name='Sound' level='2'/>"), options));
  CHECK_THROWS_WITH_AS(RuntimeSession::create(xml("Core", "<component name='Foreign' level='1'/>"), options),
                       doctest::Contains("Foreign:1"), std::invalid_argument);
  CHECK_THROWS_WITH_AS(RuntimeSession::create(xml("Unrecognized"), options),
                       doctest::Contains("Unsupported X3D profile Unrecognized"), std::invalid_argument);
  CHECK_THROWS_WITH_AS(RuntimeSession::create(x3d::codec::parseDocument(
                           "<X3D version='4.0'><Scene/></X3D>"), options),
                       doctest::Contains("Missing X3D profile"), std::invalid_argument);

  options.hostCapabilities = HostCapabilities{};
  CHECK_THROWS_WITH_AS(RuntimeSession::create(xml("Core"), options),
                       doctest::Contains("Core:1"), std::invalid_argument);
}

TEST_CASE("RuntimeSession: host capability admission includes profile exceptions and edition") {
  SessionOptions options;
  options.hostCapabilities = HostCapabilities{profileComponents(Profile::Interchange, X3DVersion{4, 0}), {}};
  const auto interchange = x3d::codec::parseDocument("<X3D version='4.0' profile='Interchange'><Scene/></X3D>");
  CHECK_THROWS_WITH_AS(RuntimeSession::create(interchange, options), doctest::Contains("MultiTexture"),
                       std::invalid_argument);
  options.hostCapabilities->components.push_back({"Texturing", 3});
  CHECK(RuntimeSession::create(interchange, options));

  options.hostCapabilities = HostCapabilities{profileComponents(Profile::Full, X3DVersion{4, 0}), {}};
  const auto full = [](std::string version) {
    return x3d::codec::parseDocument("<X3D version='" + version + "' profile='Full'>"
        "<head><component name='Text' level='1'/></head><Scene/></X3D>");
  };
  CHECK(RuntimeSession::create(full("4.0"), options));
  CHECK_THROWS_WITH_AS(RuntimeSession::create(full("4.1"), options), doctest::Contains("Text:2"),
                       std::invalid_argument);
}

TEST_CASE("RuntimeSession hands off eight simultaneous authored lights for each lighting profile") {
  struct ProfileLights {
    std::string_view profile;
    bool positionalLights;
  };
  constexpr ProfileLights profiles[] = {
      {"Interchange", false}, {"Interactive", true}, {"MPEG4Interactive", true},
      {"Immersive", true}, {"Full", true}, {"CADInterchange", false},
      {"MedicalInterchange", false},
  };
  constexpr std::array<std::string_view, 3> lightTypes = {
      "DirectionalLight", "PointLight", "SpotLight"};
  for (const auto &unboundPair : profiles) {
    // Not a structured binding: CAPTURE and lambdas capture these (clang 14).
    const auto &profile = unboundPair.profile;
    const auto &positionalLights = unboundPair.positionalLights;
    CAPTURE(profile);
    std::string xml = "<X3D version='4.0' profile='" + std::string(profile) + "'><Scene><Group>";
    for (int i = 0; i < 8; ++i) {
      const auto type = lightTypes[positionalLights ? i % lightTypes.size() : 0];
      xml += "<" + std::string(type) + " DEF='Light" + std::to_string(i) +
             "' global='false'";
      if (type != "DirectionalLight") xml += " location='0 0 4'";
      xml += "/>";
    }
    xml += R"(<DirectionalLight DEF="Spare" on="false"/>)";
    const std::string_view geometry = profile == "CADInterchange"
        ? R"(<IndexedTriangleSet index="0 1 2"><Coordinate point="0 0 0 1 0 0 0 1 0"/></IndexedTriangleSet>)"
        : "<Box/>";
    const auto addShape = [&](std::string_view name) {
      xml += "<Shape DEF='" + std::string(name) + "'><Appearance><Material/></Appearance>";
      xml += geometry;
      xml += "</Shape>";
    };
    addShape("Inside");
    xml += "</Group>";
    addShape("Outside");
    xml += "</Scene></X3D>";
    auto doc = x3d::codec::parseDocument(xml);
    const auto validation = validate(doc);
    for (const auto &diagnostic : validation.diagnostics)
      CHECK_MESSAGE(false, diagnostic.message);
    REQUIRE(validation.valid());
    auto session = RuntimeSession::create(std::move(doc));
    auto &extractor = session->extractor();
    const auto checkLights = [&](const auto &snapshot, std::string_view absent) {
      REQUIRE(snapshot.added.size() == 2);
      const auto &lights = extractor.snapshotLights();
      REQUIRE(lights.size() == 8);
      const auto idOf = [&](std::string_view name) {
        const auto node = session->scene().resolve(std::string(name));
        REQUIRE(node);
        const auto id = std::ranges::find_if(snapshot.added, [&](auto item) {
          return extractor.item(item).path.back() == node.get();
        });
        REQUIRE(id != snapshot.added.end());
        return *id;
      };
      const auto &inside = extractor.lightsOf(idOf("Inside"));
      REQUIRE(inside.size() == 8);
      CHECK(extractor.lightsOf(idOf("Outside")).empty());
      for (int i = 0; i < 9; ++i) {
        const std::string name = i == 8 ? "Spare" : "Light" + std::to_string(i);
        const auto node = session->scene().resolve(name);
        REQUIRE(node);
        CHECK(std::ranges::count_if(inside, [&](std::size_t index) {
          return lights.at(index).node == node.get();
        }) == (name == absent ? 0 : 1));
      }
    };
    checkLights(extractor.fullSnapshot(), "Spare");
    session->context().postEvent(session->scene().resolve("Light0").get(), "set_on", false);
    session->context().postEvent(session->scene().resolve("Spare").get(), "set_on", true);
    session->tick(1);
    checkLights(extractor.fullSnapshot(), "Light0");
    CHECK(validateActiveLighting(*session).empty());
    session->context().postEvent(session->scene().resolve("Light0").get(), "set_on", true);
    session->tick(2);
    const auto diagnostics = validateActiveLighting(*session);
    REQUIRE(diagnostics.size() == 1);
    CHECK(diagnostics.front().message == std::string(profile) +
          " allows eight simultaneous lights per presentation layer, found 9");
  }
}

TEST_CASE("active lighting validation observes routed changes and viewer-dependent LOD") {
  std::string eight;
  for (int i = 0; i < 8; ++i) eight += "<DirectionalLight/>";
  const auto xml = "<X3D version='4.0' profile='Full'><Scene>"
      "<Viewpoint DEF='Eye' position='0 0 10'/><BooleanFilter DEF='Control'/>"
      "<ProtoDeclare name='Lamp'><ProtoBody><Group/><DirectionalLight/></ProtoBody></ProtoDeclare>"
      "<Switch DEF='Switch' whichChoice='-1'><ProtoInstance name='Lamp'/></Switch>"
      "<LOD range='5'><Group DEF='Near'>" + eight + "<DirectionalLight DEF='Spare' on='false'/></Group>"
      "<Group>" + eight + "</Group></LOD>"
      "<ROUTE fromNode='Control' fromField='inputTrue' toNode='Spare' toField='set_on'/>"
      "<ROUTE fromNode='Control' fromField='inputFalse' toNode='Spare' toField='set_on'/>"
      "</Scene></X3D>";
  auto session = RuntimeSession::create(x3d::codec::parseDocument(xml));
  REQUIRE(session->routes().routesAdded == 2);
  const auto eye = session->scene().resolve("Eye");
  const auto control = session->scene().resolve("Control");
  REQUIRE(eye);
  REQUIRE(control);
  auto &context = session->context();
  session->tick(0);
  CHECK(validateActiveLighting(*session).empty());

  context.postEvent(control.get(), "set_boolean", true);
  session->tick(1);
  CHECK(validateActiveLighting(*session).empty());
  context.postEvent(eye.get(), "set_position", SFVec3f{0, 0, 2});
  session->tick(2);
  const auto increased = validateActiveLighting(*session);
  REQUIRE(increased.size() == 1);
  CHECK(increased.front().severity == DiagnosticSeverity::Error);
  CHECK(increased.front().message == "Full allows eight simultaneous lights per presentation layer, found 9");
  // The static validator still observes the provable lower bound across LOD choices.
  CHECK(validate(session->document()).valid());

  context.postEvent(control.get(), "set_boolean", false);
  session->tick(3);
  CHECK(validateActiveLighting(*session).empty());

  const auto near = session->scene().resolve("Near");
  REQUIRE(near);
  const MFNode extra{std::make_shared<x3d::nodes::DirectionalLight>()};
  context.postEvent(near.get(), "addChildren", extra);
  session->tick(4);
  REQUIRE(validateActiveLighting(*session).size() == 1);
  context.postEvent(near.get(), "removeChildren", extra);
  session->tick(5);
  CHECK(validateActiveLighting(*session).empty());

  context.postEvent(session->scene().resolve("Switch").get(), "set_whichChoice", SFInt32{0});
  session->tick(6);
  const auto switched = validateActiveLighting(*session);
  REQUIRE(switched.size() == 1);
  CHECK(switched.front().message.ends_with("found 9"));

  SessionOptions limited;
  limited.meshOptions.maxWalkVisits = 1;
  auto shortWalk = RuntimeSession::create(x3d::codec::parseDocument(xml), limited);
  const auto incomplete = validateActiveLighting(*shortWalk);
  REQUIRE(incomplete.size() == 1);
  CHECK(incomplete.front().severity == DiagnosticSeverity::Warning);
  CHECK(incomplete.front().message.find("traversal budget was exhausted") != std::string::npos);
}

TEST_CASE("active lighting validation uses each layer viewer and each loaded source") {
  std::string eight;
  for (int i = 0; i < 8; ++i) eight += "<DirectionalLight/>";
  const auto layerDoc = "<X3D version='4.0' profile='Full'><Scene>"
      "<Viewpoint position='0 0 10'/><LayerSet order='0 1' activeLayer='0'><Layer>"
      "<Viewpoint position='0 0 2'/><LOD range='5'><Group>" + eight + "<DirectionalLight/>"
      "</Group><Group>" + eight + "</Group></LOD></Layer></LayerSet></Scene></X3D>";
  auto layers = RuntimeSession::create(x3d::codec::parseDocument(layerDoc));
  layers->tick(0);
  const auto layerIssues = validateActiveLighting(*layers);
  REQUIRE(layerIssues.size() == 1);
  CHECK(layerIssues.front().message.ends_with("found 9"));

  const InlineResolver resolver = [&](const auto &urls, const auto &) {
    const std::string ninth = urls.front().ends_with("near.x3d") ? "<DirectionalLight/>" : "";
    auto tile = x3d::codec::parseDocument("<X3D version='4.0' profile='Interchange'><Scene>" +
        eight + ninth + "</Scene></X3D>");
    return std::make_shared<Scene>(std::move(tile.scene));
  };
  auto world = x3d::codec::parseDocument("<X3D version='4.0' profile='Full'><Scene>" + eight +
      "<Viewpoint DEF='Eye' position='0 0 30'/><Inline DEF='Shared' url='&quot;light.x3d&quot;'/><Group>"
      "<Inline USE='Shared'/></Group><GeoLOD DEF='Tiles' geoSystem='&quot;GC&quot;' range='10'"
      " rootUrl='&quot;far.x3d&quot;' child1Url='&quot;near.x3d&quot;'/></Scene></X3D>",
      x3d::codec::Encoding::XML, "", {}, resolver);
  REQUIRE(world.scene.expandedInlineScenes.size() == 1);
  SessionOptions options;
  options.inlineResolver = resolver;
  auto session = RuntimeSession::create(std::move(world), options);
  session->tick(0);
  CHECK(validateActiveLighting(*session).empty());
  session->context().postEvent(session->scene().resolve("Eye").get(), "set_position", SFVec3f{0, 0, 2});
  session->tick(1);
  const auto tileIssues = validateActiveLighting(*session);
  REQUIRE(tileIssues.size() == 1);
  CHECK(tileIssues.front().message == "Interchange allows eight simultaneous lights per presentation layer, found 9");
  session->context().postEvent(session->scene().resolve("Eye").get(), "set_position", SFVec3f{0, 0, 30});
  session->tick(2);
  CHECK(validateActiveLighting(*session).empty());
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

TEST_CASE("RuntimeSession: capability admission checks an already expanded Inline") {
  const InlineResolver resolver = [](const auto &, const auto &) {
    auto child = x3d::codec::parseDocument(
        "<X3D version='4.0' profile='Interchange'><Scene/></X3D>");
    return std::make_shared<Scene>(std::move(child.scene));
  };
  auto doc = x3d::codec::parseDocument(
      "<X3D version='4.0' profile='Full'><Scene>"
      "<Inline url='&quot;child.x3d&quot;'/></Scene></X3D>",
      x3d::codec::Encoding::XML, "", {}, resolver);
  REQUIRE(doc.scene.expandedInlineScenes.size() == 1);
  SessionOptions options;
  options.hostCapabilities = HostCapabilities{{}, {Profile::Full}};
  CHECK(RuntimeSession::create(doc, options));

  doc.setProfileToken("Core");
  CHECK_THROWS_WITH_AS(RuntimeSession::create(doc, options),
                       doctest::Contains("Loaded Inline exceeds the containing X3D declarations"),
                       std::invalid_argument);
  options.hostCapabilities = HostCapabilities{{{"Core", 1}}, {}};
  CHECK_THROWS_WITH_AS(RuntimeSession::create(std::move(doc), options),
                       doctest::Contains("Unsupported components for loaded Inline"), std::invalid_argument);
}

TEST_CASE("RuntimeSession: a deferred Inline cannot widen the host profile through an annex exception") {
  const auto version = X3DVersion{4, 0};
  const auto components = profileComponents(Profile::Interchange, version);
  std::string root = "<X3D version='4.0' profile='Core'><head>";
  for (const auto &[name, level] : components)
    root += "<component name='" + name + "' level='" + std::to_string(level) + "'/>";
  root += "<component name='Networking' level='3'/></head><Scene>"
          "<Inline DEF='Deferred' load='false' url='&quot;child.x3d&quot; &quot;absent.x3d&quot;'/>"
          "</Scene></X3D>";
  unsigned requests = 0;
  const InlineResolver resolver = [&](const auto &urls, const auto &) -> std::shared_ptr<Scene> {
    REQUIRE(urls.size() == 1);
    ++requests;
    if (urls.front() != "child.x3d") return nullptr;
    auto child = x3d::codec::parseDocument(
        "<X3D version='4.0' profile='Interchange'><Scene/></X3D>");
    return std::make_shared<Scene>(std::move(child.scene));
  };
  auto doc = x3d::codec::parseDocument(root, x3d::codec::Encoding::XML, "", {}, resolver);
  SessionOptions options;
  options.hostCapabilities = HostCapabilities{components, {}};
  options.hostCapabilities->components.push_back({"Networking", 3});
  options.inlineResolver = resolver;
  auto session = RuntimeSession::create(std::move(doc), options);
  auto &ctx = session->context();
  auto deferred = session->scene().resolve("Deferred");
  REQUIRE(deferred);
  session->tick(0);
  CHECK(requests == 0);

  REQUIRE(ctx.writeField(deferred.get(), "load", SFBool{true}) == FieldWriteResult::Ok);
  session->tick(1);
  CHECK(requests == 2);
  CHECK(session->scene().expandedInlineScenes.empty());
  CHECK(session->scene().pendingInlines.empty());
  const auto &warnings = session->document().inlineWarnings;
  REQUIRE(warnings.size() == 1);
  CHECK(warnings.front().resource.reason == ResourceDiagnostic::Reason::CapabilityMismatch);
  CHECK(warnings.front().detail.find("Texturing:3") != std::string::npos);
  session->tick(2);
  CHECK(requests == 2);
}

TEST_CASE("StaticGroup suppresses private PROTO peer events only for frozen instances") {
  auto doc = x3d::codec::parseDocument(R"(<X3D version="4.0" profile="Full"><Scene>
    <ProtoDeclare name="Clock">
      <ProtoBody><WorldInfo/><TimeSensor cycleInterval="1" loop="true"/></ProtoBody>
    </ProtoDeclare>
    <ProtoDeclare name="Wrapper"><ProtoBody><ProtoInstance name="Clock"/></ProtoBody></ProtoDeclare>
    <StaticGroup><ProtoInstance name="Wrapper" DEF="Fixed"/></StaticGroup>
    <ProtoInstance name="Wrapper" DEF="Live"/>
  </Scene></X3D>)");
  auto session = RuntimeSession::create(std::move(doc));
  const auto &peers = session->scene().protoPeerNodes;
  REQUIRE(peers.size() == 2);
  auto &ctx = session->context();
  CHECK(ctx.isStaticDescendant(peers[0].get()));
  CHECK_FALSE(ctx.isStaticDescendant(peers[1].get()));
  unsigned frozenEvents = 0, liveEvents = 0;
  ctx.observe(peers[0].get(), "time", [&](const auto &) { ++frozenEvents; });
  ctx.observe(peers[1].get(), "time", [&](const auto &) { ++liveEvents; });
  session->tick(0.1);
  session->tick(0.2);
  CHECK(frozenEvents == 0);
  CHECK(liveEvents == 2);
}

TEST_CASE("StaticGroup freezes PROTO peers hoisted from a loaded Inline") {
  const auto resolvers = x3d::codec::assetResolversFrom([](const std::string &, AssetKind) {
    const std::string content = R"(<X3D version="4.0" profile="Full"><Scene>
      <ProtoDeclare name="Clock"><ProtoBody>
        <WorldInfo/><TimeSensor loop="true"/>
      </ProtoBody></ProtoDeclare>
      <ProtoInstance name="Clock"/>
    </Scene></X3D>)";
    return AssetResult::makeReady({content.begin(), content.end()});
  });
  auto doc = x3d::codec::parseDocument(
      R"(<X3D version="4.0" profile="Full"><Scene><StaticGroup>)"
      R"(<Inline url='"clock.x3d"'/></StaticGroup></Scene></X3D>)",
      x3d::codec::Encoding::XML, "memory://static", resolvers.proto, resolvers.inlineScene);
  auto session = RuntimeSession::create(std::move(doc));
  const auto &peers = session->scene().protoPeerNodes;
  REQUIRE(peers.size() == 1);
  CHECK(session->context().isStaticDescendant(peers.front().get()));
  unsigned clockEvents = 0;
  session->context().observe(peers.front().get(), "time", [&](const auto &) { ++clockEvents; });
  session->tick(0.1);
  CHECK(clockEvents == 0);
}

namespace {
// A Transform driven by a TimeSensor->PositionInterpolator ROUTE chain: renders
// from buildSceneGraph, but only animates if buildFrom resolved the ROUTEs.
const char *kScene = R"X3D(<?xml version="1.0" encoding="UTF-8"?>
<X3D profile="Interchange" version="4.0">
  <Scene>
    <Viewpoint DEF="VP" position="0 0 10"/>
    <Transform DEF="Mover">
      <Shape><Appearance><Material/></Appearance><Box size="1 1 1"/></Shape>
    </Transform>
    <TimeSensor DEF="Clock" cycleInterval="4" loop="true"/>
    <PositionInterpolator DEF="Path" key="0 1"
                          keyValue="0 0 0 10 0 0"/>
    <ROUTE fromNode="Clock" fromField="fraction_changed"
           toNode="Path" toField="set_fraction"/>
    <ROUTE fromNode="Path" fromField="value_changed"
           toNode="Mover" toField="translation"/>
  </Scene>
</X3D>)X3D";

X3DDocument parse() {
  return x3d::codec::parseDocument(kScene, x3d::codec::Encoding::XML);
}

} // namespace

TEST_CASE("RuntimeSession: wires both builds, so ROUTEs actually fire") {
  auto s = RuntimeSession::create(parse());

  // buildFrom ran: both authored ROUTEs resolved.
  CHECK(s->routes().routesAdded == 2);
  CHECK(s->routes().rejected.empty());

  s->fullSnapshot();
  CHECK(s->extractor().itemCount() == 1);

  // buildSceneGraph ran: the Viewpoint bound, so viewMatrix is not identity.
  // (Skipping buildSceneGraph is silent -- it leaves the camera at identity.)
  const Mat4 view = s->context().viewMatrix();
  CHECK(view.m[14] != 0.0f);

  // The ROUTE chain drives the Transform: tick and the delta reports it.
  s->tick(0.0);
  s->delta();
  s->tick(1.0);
  RenderDelta d = s->delta();
  CHECK_FALSE(d.updatedTransform.empty());
}

TEST_CASE("RuntimeSession: keyed interpolators retain 1000 keys and restore after empty input") {
  struct Example {
    const char *node;
    const char *first;
    const char *last;
    const char *output = "value_changed";
    const char *attributes = "";
  };
  MFFloat keys;
  std::string authoredKeys;
  for (int index = 0; index < 1000; ++index) {
    keys.push_back(static_cast<float>(index));
    authoredKeys += std::to_string(index) + " ";
  }
  const Example examples[] = {
      Example{"ColorInterpolator", "1 0 0", "0 1 0"},
      Example{"CoordinateInterpolator", "0 0 0", "5 0 0"},
      Example{"CoordinateInterpolator2D", "0 0", "5 0"},
      Example{"NormalInterpolator", "0 1 0", "1 0 0"},
      Example{"OrientationInterpolator", "0 0 1 0", "0 0 1 1"},
      Example{"PositionInterpolator", "0 0 0", "5 0 0"},
      Example{"PositionInterpolator2D", "0 0", "5 0"},
      Example{"ScalarInterpolator", "0", "5"},
      Example{"SplinePositionInterpolator", "0 0 0", "5 0 0"},
      Example{"SplinePositionInterpolator2D", "0 0", "5 0"},
      Example{"SplineScalarInterpolator", "0", "5"},
      Example{"SquadOrientationInterpolator", "0 0 1 0", "0 0 1 1"},
      Example{"GeoPositionInterpolator", "6378137 0 0", "6378137 0 100", "geovalue_changed",
              "geoSystem='&quot;GC&quot;'"},
  };
  for (const std::string_view profile : {"Full", "Interchange", "Interactive", "MPEG4Interactive", "Immersive"}) {
    CAPTURE(profile);
    for (const auto &example : examples) {
      const std::string_view type = example.node;
      if (profile != "Full" && (type.ends_with("2D") || type.starts_with("Spline") ||
          type.starts_with("Squad") || type.starts_with("Geo")))
        continue;
      CAPTURE(example.node);
      std::string values;
      for (std::size_t index = 1; index < keys.size(); ++index)
        values += std::string(example.first) + " ";
      values += example.last;
      const std::string scene = "<X3D profile='" + std::string(profile) + "' version='4.0'><Scene><" +
          example.node + " DEF='I' " + example.attributes + " key='" +
          authoredKeys + "' keyValue='" + values + "'/></Scene></X3D>";
      auto session = RuntimeSession::create(x3d::codec::parseDocument(scene, x3d::codec::Encoding::XML));
      auto node = session->scene().resolve("I");
      REQUIRE(node);
      CHECK(std::any_cast<MFFloat>(findField(*node, "key")->get(*node)) == keys);
      auto &ctx = session->context();
      std::vector<double> times;
      std::vector<std::string> output;
      ctx.observe(node.get(), example.output, [&](const X3DExecutionContext::FieldEvent &event) {
        times.push_back(event.time);
        output.push_back(x3d::codec::formatValue(event.type(), event.value));
      });
      ctx.postEvent(node.get(), "set_fraction", SFFloat{999});
      session->tick(1);
      CHECK(times == std::vector<double>{1});
      CHECK(output == std::vector<std::string>{example.last});

      ctx.postEvent(node.get(), "set_key", MFFloat{});
      session->tick(2);
      ctx.postEvent(node.get(), "set_fraction", SFFloat{999});
      session->tick(3);
      CHECK(times == std::vector<double>{1});

      ctx.postEvent(node.get(), "set_key", keys);
      session->tick(4);
      CHECK(times == std::vector<double>{1});
      ctx.postEvent(node.get(), "set_fraction", SFFloat{0});
      session->tick(5);
      CHECK(times == std::vector<double>{1, 5});
      CHECK(output == std::vector<std::string>{example.last, example.first});
    }
  }
}

TEST_CASE("RuntimeSession: interpolators deliver complete coordinate and normal rows at profile limits") {
  struct Example {
    std::string_view profile, node, first, second;
    std::size_t width;
    float expectedX;
  };
  for (const auto &e : {
      Example{"Interchange", "CoordinateInterpolator", "0 0 0 ", "2 0 0 ", 15000, 1},
      Example{"Interactive", "CoordinateInterpolator", "0 0 0 ", "2 0 0 ", 15000, 1},
      Example{"MPEG4Interactive", "CoordinateInterpolator", "0 0 0 ", "2 0 0 ", 15000, 1},
      Example{"Immersive", "CoordinateInterpolator", "0 0 0 ", "2 0 0 ", 15000, 1},
      Example{"Full", "CoordinateInterpolator", "0 0 0 ", "2 0 0 ", 15000, 1},
      Example{"Full", "CoordinateInterpolator2D", "0 0 ", "2 0 ", 15000, 1},
      Example{"Interchange", "NormalInterpolator", "0 0 1 ", "1 0 0 ", 7500, 0.70710678f},
      Example{"Interactive", "NormalInterpolator", "0 0 1 ", "1 0 0 ", 7500, 0.70710678f},
      Example{"Immersive", "NormalInterpolator", "0 0 1 ", "1 0 0 ", 15000, 0.70710678f},
      Example{"Full", "NormalInterpolator", "0 0 1 ", "1 0 0 ", 15000, 0.70710678f},
  }) {
    CAPTURE(e.profile);
    CAPTURE(e.node);
    std::string values;
    for (const auto tuple : {e.first, e.second})
      for (std::size_t i = 0; i < e.width; ++i) values += tuple;
    const auto xml = "<X3D version='4.0' profile='" + std::string(e.profile) + "'><Scene><" +
        std::string(e.node) + " DEF='Motion' key='0 1' keyValue='" + values + "'/></Scene></X3D>";
    auto session = RuntimeSession::create(x3d::codec::parseDocument(xml));
    const auto motion = session->scene().resolve("Motion");
    REQUIRE(motion);
    int deliveries = 0;
    const auto check = [&](const auto &row) {
      REQUIRE(row.size() == e.width);
      CHECK(row.front().x == doctest::Approx(e.expectedX));
      CHECK(row.back().x == doctest::Approx(e.expectedX));
    };
    auto &ctx = session->context();
    ctx.observe(motion.get(), "value_changed", [&](const X3DExecutionContext::FieldEvent &event) {
      ++deliveries;
      if (e.node == "CoordinateInterpolator2D")
        check(std::any_cast<const MFVec2f &>(event.value));
      else
        check(std::any_cast<const MFVec3f &>(event.value));
    });
    ctx.postEvent(motion.get(), "set_fraction", SFFloat{0.5f});
    session->tick(1);
    CHECK(deliveries == 1);
  }
}

TEST_CASE("RuntimeSession: extraction consumes 15000 routed coordinates and authored normals") {
  const auto positionRow = [](std::string_view z) {
    std::string points;
    for (int face = 0; face < 5000; ++face) {
      const auto left = std::to_string(2 * face);
      const auto right = std::to_string(2 * face + 1);
      points += left + " 0 ";
      points += z;
      points += right + " 0 ";
      points += z;
      points += left + " 1 ";
      points += z;
    }
    return points;
  };
  const auto points = positionRow("0 ");
  const auto keyValues = points + positionRow("2 ");
  std::string normals;
  for (int vertex = 1; vertex < 15000; ++vertex) normals += "0 0 1 ";
  normals += "0 0.6 0.8";
  for (const std::string_view profile : {"Interchange", "Interactive", "MPEG4Interactive",
                                         "Immersive", "Full", "MedicalInterchange"}) {
    CAPTURE(profile);
    const std::string normalNode = profile == "MPEG4Interactive"
        ? "" : "<Normal vector='" + normals + "'/>";
    const auto xml = "<X3D version='4.0' profile='" + std::string(profile) +
        "'><Scene><Shape><TriangleSet><Coordinate DEF='Points' point='" + points + "'/>" +
        normalNode + "</TriangleSet></Shape><CoordinateInterpolator DEF='Motion' key='0 1' keyValue='" +
        keyValues + "'/><ROUTE fromNode='Motion' fromField='value_changed' toNode='Points' "
        "toField='set_point'/></Scene></X3D>";
    auto session = RuntimeSession::create(x3d::codec::parseDocument(xml));
    REQUIRE(session->routes().routesAdded == 1);
    const auto motion = session->scene().resolve("Motion");
    REQUIRE(motion);
    session->context().postEvent(motion.get(), "set_fraction", SFFloat{0.5f});
    session->tick(1);
    const auto snapshot = session->fullSnapshot();
    REQUIRE(snapshot.added.size() == 1);
    const auto &item = session->extractor().item(snapshot.added.front());
    REQUIRE(item.mesh);
    REQUIRE(item.mesh->positions.size() == 15000);
    CHECK(item.mesh->positions.front().z == doctest::Approx(1));
    CHECK(item.mesh->positions.back().z == doctest::Approx(1));
    if (!normalNode.empty()) {
      REQUIRE(item.mesh->normals.size() == 15000);
      CHECK(item.mesh->normals.front().z == doctest::Approx(1));
      CHECK(item.mesh->normals.back().y == doctest::Approx(0.6));
      CHECK(item.mesh->normals.back().z == doctest::Approx(0.8));
    }
  }
}

TEST_CASE("RuntimeSession: mesh extraction reaches the last geometric property at profile capacity") {
  enum class Property { Position, Color, ColorRgba, Tex2D, Tex3D, Tex4D, Fog };
  struct Case {
    std::string_view profile, type, field, tuple, tail;
    std::size_t count;
    Property property;
  };
  for (const auto &c : {
      Case{"Interchange", "Coordinate", "point", "0 0 0 ", "0 1 0", 65535, Property::Position},
      Case{"Interactive", "Coordinate", "point", "0 0 0 ", "0 1 0", 65535, Property::Position},
      Case{"MPEG4Interactive", "Coordinate", "point", "0 0 0 ", "0 1 0", 65535, Property::Position},
      Case{"MedicalInterchange", "Coordinate", "point", "0 0 0 ", "0 1 0", 65535, Property::Position},
      Case{"Immersive", "Coordinate", "point", "0 0 0 ", "0 1 0", 15000, Property::Position},
      Case{"Full", "Coordinate", "point", "0 0 0 ", "0 1 0", 15000, Property::Position},
      Case{"Full", "CoordinateDouble", "point", "0 0 0 ", "0 1 0", 15000, Property::Position},
      Case{"MedicalInterchange", "CoordinateDouble", "point", "0 0 0 ", "0 1 0", 65535, Property::Position},
      Case{"Full", "GeoCoordinate", "point", "0 0 0 ", "0 1 0", 15000, Property::Position},
      Case{"Interchange", "TextureCoordinate", "point", "0 0 ", "0.5 0.25", 65535, Property::Tex2D},
      Case{"MPEG4Interactive", "TextureCoordinate", "point", "0 0 ", "0.5 0.25", 65535, Property::Tex2D},
      Case{"Interactive", "TextureCoordinate", "point", "0 0 ", "0.5 0.25", 15000, Property::Tex2D},
      Case{"Immersive", "TextureCoordinate", "point", "0 0 ", "0.5 0.25", 15000, Property::Tex2D},
      Case{"Full", "TextureCoordinate", "point", "0 0 ", "0.5 0.25", 15000, Property::Tex2D},
      Case{"MedicalInterchange", "TextureCoordinate", "point", "0 0 ", "0.5 0.25", 65535, Property::Tex2D},
      Case{"Full", "TextureCoordinate3D", "point", "0 0 0 ", "0.5 0.25 0.125", 15000, Property::Tex3D},
      Case{"MedicalInterchange", "TextureCoordinate3D", "point", "0 0 0 ", "0.5 0.25 0.125", 65535, Property::Tex3D},
      Case{"Full", "TextureCoordinate4D", "point", "0 0 0 1 ", "1 0.5 0.25 2", 15000, Property::Tex4D},
      Case{"MedicalInterchange", "TextureCoordinate4D", "point", "0 0 0 1 ", "1 0.5 0.25 2", 65535, Property::Tex4D},
      Case{"Full", "FogCoordinate", "depth", "0 ", "0.75", 15000, Property::Fog},
      Case{"Full", "Color", "color", "1 0 0 ", "0 1 0", 15000, Property::Color},
      Case{"Full", "ColorRGBA", "color", "1 0 0 1 ", "0 1 0 0.25", 15000, Property::ColorRgba},
  }) {
    CAPTURE(c.profile);
    CAPTURE(c.type);
    const bool isPosition = c.property == Property::Position;
    const auto positionRow = [&] {
      std::string points = "0 0 0 1 0 0 ";
      for (std::size_t i = 2; i + 1 < c.count; ++i) points += "0 0 0 ";
      return points + "0 1 0";
    };
    std::string childNodes;
    if (!isPosition) childNodes = "<Coordinate point='" + positionRow() + "'/>";
    childNodes += "<" + std::string(c.type);
    if (c.type == "GeoCoordinate") childNodes += " geoSystem='&quot;GC&quot;'";
    childNodes += " " + std::string(c.field) + "='";
    if (isPosition) {
      childNodes += positionRow();
    } else {
      for (std::size_t i = 1; i < c.count; ++i) childNodes += c.tuple;
      childNodes += c.tail;
    }
    childNodes += "'/>";
    const auto index = std::to_string(c.count - 1);
    const auto xml = "<X3D version='4.0' profile='" + std::string(c.profile) +
        "'><Scene><Shape><IndexedFaceSet coordIndex='0 1 " + index + " -1'>" + childNodes +
        "</IndexedFaceSet></Shape></Scene></X3D>";
    auto session = RuntimeSession::create(x3d::codec::parseDocument(xml));
    const auto snapshot = session->fullSnapshot();
    REQUIRE(snapshot.added.size() == 1);
    const auto &item = session->extractor().item(snapshot.added.front());
    REQUIRE(item.mesh);
    const auto &mesh = *item.mesh;
    const auto at = std::ranges::find(mesh.sourceCoordIndex, c.count - 1);
    REQUIRE(at != mesh.sourceCoordIndex.end());
    const auto i = static_cast<std::size_t>(at - mesh.sourceCoordIndex.begin());
    CHECK(mesh.positions.at(i).y == doctest::Approx(1));
    switch (c.property) {
    case Property::Position: break;
    case Property::Color:
    case Property::ColorRgba:
      CHECK(mesh.colors.at(i).g == doctest::Approx(1));
      CHECK(mesh.colors.at(i).a == doctest::Approx(c.property == Property::ColorRgba ? 0.25 : 1));
      CHECK(mesh.colorsHaveAlpha == (c.property == Property::ColorRgba));
      break;
    case Property::Tex2D:
      CHECK(mesh.texcoords.at(i) == SFVec2f{0.5f, 0.25f});
      break;
    case Property::Tex3D:
    case Property::Tex4D:
      CHECK(mesh.texcoords3.at(i) == SFVec3f{0.5f, 0.25f, 0.125f});
      break;
    case Property::Fog:
      CHECK(mesh.fogDepths.at(i) == doctest::Approx(0.75));
      break;
    }
  }
}

TEST_CASE("CADInterchange accepts the geometric property limits and extracts the last indexed tuple") {
  const auto store = [](auto &node, std::string_view field, auto values) {
    const auto *info = findField(node, field);
    REQUIRE(info);
    REQUIRE(info->set);
    info->set(node, std::move(values));
  };
  const auto exercise = [&]<class T>(std::string_view type, std::string_view field, std::size_t count,
                                     T filler, T tail, const auto &checkMesh) {
    CAPTURE(type);
    const bool isCoordinate = type == "Coordinate";
    const auto xml = "<X3D version='4.0' profile='CADInterchange'><Scene><Shape>"
        "<IndexedTriangleSet index='0 1 " + std::to_string(count - 1) + "'>" +
        (isCoordinate ? "" : "<Coordinate DEF='Positions'/>") + "<" + std::string(type) +
        " DEF='Data'/></IndexedTriangleSet></Shape></Scene></X3D>";
    auto doc = x3d::codec::parseDocument(xml);
    const auto property = doc.scene.resolve("Data");
    REQUIRE(property);
    store(*property, field, std::vector<T>(count + 1, filler));
    const auto tooMany = validate(doc);
    REQUIRE(tooMany.diagnostics.size() == 1);
    CHECK(tooMany.diagnostics.front().category == DiagnosticCategory::Range);
    CHECK(tooMany.diagnostics.front().message.starts_with(std::string(type) + "." + std::string(field)));
    if constexpr (std::is_same_v<T, SFVec3f>) {
      if (isCoordinate) {
        MFVec3f positions(count, filler);
        positions[1] = {1, 0, 0};
        positions.back() = tail;
        store(*property, field, std::move(positions));
      }
    }
    if (!isCoordinate) {
      std::vector<T> values(count, filler);
      values.back() = tail;
      store(*property, field, std::move(values));
      const auto coord = doc.scene.resolve("Positions");
      REQUIRE(coord);
      MFVec3f positions(count);
      positions[1] = {1, 0, 0};
      positions.back() = {0, 1, 0};
      store(*coord, "point", std::move(positions));
    }
    CHECK(validate(doc).valid());

    auto session = RuntimeSession::create(std::move(doc));
    const auto snapshot = session->fullSnapshot();
    REQUIRE(snapshot.added.size() == 1);
    const auto &mesh = session->extractor().item(snapshot.added.front()).mesh;
    REQUIRE(mesh);
    REQUIRE(mesh->positions.size() == 3);
    const auto at = std::ranges::find(mesh->sourceCoordIndex, count - 1);
    REQUIRE(at != mesh->sourceCoordIndex.end());
    const auto i = static_cast<std::size_t>(at - mesh->sourceCoordIndex.begin());
    CHECK(mesh->positions.at(i) == SFVec3f{0, 1, 0});
    checkMesh(*mesh, i, tail);
  };
  exercise("Coordinate", "point", 16'777'216, SFVec3f{}, SFVec3f{0, 1, 0},
      [](const MeshData &mesh, std::size_t i, const SFVec3f &tail) {
        CHECK(mesh.positions.at(i) == tail);
      });
  exercise("Color", "color", 5'592'405, SFColor{1, 0, 0}, SFColor{0, 1, 0},
      [](const MeshData &mesh, std::size_t i, const SFColor &tail) {
        CHECK(mesh.colors.at(i) == SFColorRGBA{tail.r, tail.g, tail.b, 1});
      });
  exercise("ColorRGBA", "color", 4'194'304, SFColorRGBA{1, 0, 0, 1}, SFColorRGBA{0, 1, 0, 0.25f},
      [](const MeshData &mesh, std::size_t i, const SFColorRGBA &tail) {
        CHECK(mesh.colorsHaveAlpha);
        CHECK(mesh.colors.at(i) == tail);
      });
  exercise("Normal", "vector", 5'592'405, SFVec3f{0, 0, 1}, SFVec3f{0, 0.6f, 0.8f},
      [](const MeshData &mesh, std::size_t i, const SFVec3f &tail) {
        CHECK(mesh.normals.at(i).y == doctest::Approx(tail.y));
        CHECK(mesh.normals.at(i).z == doctest::Approx(tail.z));
      });
  exercise("TextureCoordinate", "point", 5'592'405, SFVec2f{}, SFVec2f{0.5f, 0.25f},
      [](const MeshData &mesh, std::size_t i, const SFVec2f &tail) {
        CHECK(mesh.texcoords.at(i) == tail);
      });
}

// Run separately with --no-skip because the real annex boundary requires
// over sixteen million distinct nodes and a raised parse node budget.
TEST_CASE("CADInterchange validates the exact group child capacity" * doctest::skip()) {
  constexpr std::size_t childLimit = 16'777'216;
  constexpr std::string_view child = "Group{} ";
  std::string text = "#X3D V4.0 utf8\nPROFILE CADInterchange\nDEF Parent Group { children [ ";
  text.reserve(text.size() + childLimit * child.size() + 32);
  for (std::size_t i = 1; i < childLimit; ++i) text += child;
  text += "DEF Last Group{} ] }";

  x3d::codec::ParseLimits limits;
  limits.maxNodes = childLimit + 1; // the children and their parent
  auto doc = x3d::codec::parseDocument(text, x3d::codec::Encoding::ClassicVRML, "",
                                     {}, {}, "", limits);
  std::string{}.swap(text);
  const auto parent = std::dynamic_pointer_cast<x3d::nodes::Group>(doc.scene.resolve("Parent"));
  REQUIRE(parent);
  REQUIRE(parent->getChildren().size() == childLimit);
  REQUIRE(doc.scene.resolve("Last"));
  CHECK(parent->getChildren().back() == doc.scene.resolve("Last"));
  CHECK(validate(doc).valid());

  auto children = parent->getChildren();
  children.push_back(std::make_shared<x3d::nodes::Group>());
  parent->setChildren(std::move(children));
  const auto over = validate(doc);
  REQUIRE(over.diagnostics.size() == 1);
  CHECK(over.diagnostics.front().category == DiagnosticCategory::Range);
  CHECK(over.diagnostics.front().message ==
        "Group.children allows at most 16,777,216 values in CADInterchange");
}

TEST_CASE("RuntimeSession: PointSet reaches the authored capacity of each profile") {
  for (const std::string_view profile : {"Interchange", "Interactive", "MPEG4Interactive",
                                         "Immersive", "Full", "MedicalInterchange", "CADInterchange"}) {
    CAPTURE(profile);
    const std::size_t count = profile == "CADInterchange" ? 5'592'405 : 5'000;
    const auto xml = "<X3D version='4.0' profile='" + std::string(profile) +
        "'><Scene><Shape><PointSet><Coordinate DEF='Points'/></PointSet></Shape></Scene></X3D>";
    auto doc = x3d::codec::parseDocument(xml);
    const auto coordinate = doc.scene.resolve("Points");
    REQUIRE(coordinate);
    const auto *field = findField(*coordinate, "point");
    REQUIRE(field);
    field->set(*coordinate, MFVec3f(count + 1));
    const auto over = validate(doc);
    REQUIRE(over.diagnostics.size() == 1);
    CHECK(over.diagnostics.front().message.starts_with("PointSet.coord allows at most "));
    MFVec3f values(count);
    values.back() = {0, 1, 0};
    field->set(*coordinate, std::move(values));
    CHECK(validate(doc).valid());
    auto session = RuntimeSession::create(std::move(doc));
    const auto snapshot = session->fullSnapshot();
    REQUIRE(snapshot.added.size() == 1);
    const auto &mesh = session->extractor().item(snapshot.added.front()).mesh;
    REQUIRE(mesh);
    CHECK(mesh->topology == Topology::Points);
    REQUIRE(mesh->positions.size() == count);
    CHECK(mesh->indices.back() == count - 1);
    CHECK(mesh->positions.back() == SFVec3f{0, 1, 0});
  }
}

TEST_CASE("RuntimeSession: extracts line and triangle runs at authored profile capacities") {
  const auto repeat = [](std::string_view value, int count) {
    std::string text;
    for (int i = 0; i < count; ++i) text += value;
    return text;
  };
  const auto run = [](std::string_view profile, std::string_view geometry, Topology topology,
                      std::size_t indices) {
    CAPTURE(profile);
    CAPTURE(topology);
    CAPTURE(indices);
    const auto xml = "<X3D version='4.0' profile='" + std::string(profile) +
        "'><Scene><Shape>" + std::string(geometry) + "</Shape></Scene></X3D>";
    auto doc = x3d::codec::parseDocument(xml);
    REQUIRE(validate(doc).valid());
    auto session = RuntimeSession::create(std::move(doc));
    const auto snapshot = session->fullSnapshot();
    REQUIRE(snapshot.added.size() == 1);
    const auto &mesh = session->extractor().item(snapshot.added.front()).mesh;
    REQUIRE(mesh);
    CHECK(mesh->topology == topology);
    CHECK(mesh->indices.size() == indices);
  };
  const auto linePoints = repeat("0 0 0 1 0 0 0 1 0 ", 5000);
  const auto chain = repeat("0 1 2 ", 5000);
  const auto fansWithSeparators = repeat("0 1 2 -1 ", 3750);
  const auto threePoints = "<Coordinate point='0 0 0 1 0 0 0 1 0'/>";
  // The runs test index counts and topology. Use flat normals so repeated
  // corners do not trigger smoothing across thousands of incident triangles.
  const std::string flatNormals = " normalPerVertex='false'";
  for (const std::string_view profile : {"Interchange", "Interactive", "MPEG4Interactive",
                                         "Immersive", "Full", "MedicalInterchange"}) {
    run(profile, "<LineSet vertexCount='15000'><Coordinate point='" + linePoints + "'/></LineSet>",
        Topology::Lines, 29998);
    run(profile, "<IndexedLineSet coordIndex='" + chain + "' colorIndex='" + chain + "'>" +
          threePoints + "<Color color='1 0 0 0 1 0 0 0 1'/></IndexedLineSet>",
        Topology::Lines, 29998);
    if (profile == "MPEG4Interactive") continue;
    const bool coordinateLimits = profile == "Immersive" || profile == "Full";
    const int triangles = coordinateLimits ? 5000 : 15000;
    const auto points = repeat("0 0 0 1 0 0 0 1 0 ", triangles);
    run(profile, "<TriangleSet><Coordinate point='" + points + "'/></TriangleSet>",
        Topology::Triangles, 3 * triangles);
    run(profile, "<IndexedTriangleSet" + flatNormals + " index='" + chain + "'>" + threePoints +
          "</IndexedTriangleSet>", Topology::Triangles, 15000);
    for (const auto &unboundPair : {std::pair{"TriangleFanSet", "fanCount"},
                                           std::pair{"TriangleStripSet", "stripCount"}}) {
      // Not a structured binding: CAPTURE and lambdas capture these (clang 14).
      const auto &type = unboundPair.first;
      const auto &countField = unboundPair.second;
      const auto name = std::string(type);
      CAPTURE(type);
      // Repeating the three fixed corners still defines complete triples.
      const auto caps = coordinateLimits ? "15000" : "5002 5002 5002";
      const auto vertexCount = coordinateLimits ? 15000 : 15006;
      run(profile, "<" + name + flatNormals + " " + countField + "='" + caps +
            "'><Coordinate point='" + repeat("0 0 0 1 0 0 0 1 0 ", vertexCount / 3) + "'/></" + name + ">",
          Topology::Triangles, coordinateLimits ? 44994 : 45000);
      run(profile, "<Indexed" + name + flatNormals + " index='" + fansWithSeparators + "'>" + threePoints +
            "</Indexed" + name + ">", Topology::Triangles, 11250);
      // The final run has no separator. In the profiles with a 5,000-face
      // limit that run reaches exactly the independent face bound.
      const auto count = coordinateLimits ? 15000 : 5002;
      const auto openRun = repeat("0 1 2 ", count / 3) + (count % 3 == 1 ? "0" : "");
      run(profile, "<Indexed" + name + flatNormals + " index='" + openRun + "'>" + threePoints +
            "</Indexed" + name + ">", Topology::Triangles, 3 * (count - 2));
    }
    if (coordinateLimits)
      run(profile, "<TriangleSet2D vertices='" + repeat("0 0 1 0 0 1 ", 5000) + "'/>",
          Topology::Triangles, 15000);
  }
}

namespace {

// CADInterchange geometry at the profile limit (5,592,405 elements). Each
// TEST_CASE below runs a few of these, and CTest registers each case on its
// own so they run in parallel.
constexpr int kCadLimit = 5'592'405;

struct CadCapacityCase {
  std::string_view type, field;
  std::size_t coordinateCount;
  std::size_t indexCount;
  int groupSize;
  std::size_t outputCount;
  Topology topology = Topology::Triangles;
  bool browserFaceProbe = false;
};

void checkCadCapacity(std::initializer_list<CadCapacityCase> cases) {
  for (const auto &c : cases) {
    CAPTURE(c.type);
    CAPTURE(c.browserFaceProbe);
    const auto xml = "<X3D version='4.0' profile='CADInterchange'><Scene><Shape><" +
        std::string(c.type) + " DEF='Geom'>" +
        "<Coordinate DEF='Coords'/></" + std::string(c.type) + "></Shape></Scene></X3D>";
    auto doc = x3d::codec::parseDocument(xml);
    const auto geometry = doc.scene.resolve("Geom");
    const auto coord = std::dynamic_pointer_cast<x3d::nodes::Coordinate>(doc.scene.resolve("Coords"));
    REQUIRE(geometry);
    REQUIRE(coord);
    REQUIRE(findField(*coord, "point"));
    if (const auto *normal = findField(*geometry, "normalPerVertex"))
      normal->set(*geometry, SFBool{false});
    const auto *field = c.field.empty() ? nullptr : findField(*geometry, c.field);
    if (!c.field.empty()) REQUIRE(field);
    const auto indices = [&](std::size_t length) {
      MFInt32 values(length);
      if (c.type == "IndexedTriangleFanSet") {
        // Keep vertex zero as the hub and alternate the two rim vertices
        // so every triangle has three distinct corners.
        for (std::size_t i = 1; i < length; ++i)
          values[i] = 1 + static_cast<int>((i - 1) % 2);
      } else {
        for (std::size_t i = 0; i < length; ++i)
          values[i] = static_cast<int>(i % static_cast<std::size_t>(c.groupSize));
      }
      return values;
    };
    if (c.indexCount) {
      if (!c.browserFaceProbe) {
        field->set(*geometry, indices(c.indexCount + 1));
        CHECK_FALSE(validate(doc).valid());
      }
      field->set(*geometry, indices(c.indexCount));
      if (c.type == "IndexedLineSet") {
        const auto *colorIndex = findField(*geometry, "colorIndex");
        REQUIRE(colorIndex);
        colorIndex->set(*geometry, indices(c.indexCount + 1));
        CHECK_FALSE(validate(doc).valid());
        colorIndex->set(*geometry, indices(c.indexCount));
      }
    } else if (field) {
      field->set(*geometry, MFInt32{static_cast<int>(c.coordinateCount + 1)});
      CHECK_FALSE(validate(doc).valid());
      field->set(*geometry, MFInt32{static_cast<int>(c.coordinateCount)});
    } else if (!c.browserFaceProbe) {
      coord->setPoint(MFVec3f(c.coordinateCount + 3));
      CHECK_FALSE(validate(doc).valid());
    }
    constexpr std::array<SFVec3f, 3> triangle{{{0, 0, 0}, {1, 0, 0}, {0, 1, 0}}};
    constexpr std::array<SFVec3f, 4> quad{{{0, 0, 0}, {1, 0, 0}, {1, 1, 0}, {0, 1, 0}}};
    MFVec3f points;
    points.reserve(c.coordinateCount);
    for (std::size_t i = 0; i < c.coordinateCount; ++i)
      points.push_back(c.groupSize == 3 ? triangle[i % 3] : quad[i % 4]);
    coord->setPoint(std::move(points));
    if (c.browserFaceProbe)
      CHECK_FALSE(validate(doc).valid());
    else
      REQUIRE(validate(doc).valid());

    auto session = RuntimeSession::create(std::move(doc));
    const auto snapshot = session->fullSnapshot();
    REQUIRE(snapshot.added.size() == 1);
    const auto &mesh = session->extractor().item(snapshot.added.front()).mesh;
    REQUIRE(mesh);
    CHECK_FALSE(mesh->droppedForSize);
    CHECK(mesh->topology == c.topology);
    CHECK(mesh->indices.size() == c.outputCount);
  }
}

} // namespace

TEST_CASE("RuntimeSession: CADInterchange geometry limits: lines") {
  constexpr int limit = kCadLimit;
  checkCadCapacity({
      CadCapacityCase{"LineSet", "vertexCount", limit, 0, 3, 2 * (limit - 1), Topology::Lines},
      CadCapacityCase{"IndexedLineSet", "coordIndex", 3, limit, 3, 2 * (limit - 1), Topology::Lines},
  });
}

TEST_CASE("RuntimeSession: CADInterchange geometry limits: indexed triangle and quad sets") {
  constexpr int limit = kCadLimit;
  checkCadCapacity({
      CadCapacityCase{"IndexedTriangleSet", "index", 3, limit, 3, limit},
      CadCapacityCase{"IndexedTriangleFanSet", "index", 3, limit, 3, 3 * (limit - 2)},
      CadCapacityCase{"IndexedTriangleStripSet", "index", 3, limit, 3, 3 * (limit - 2)},
      CadCapacityCase{"IndexedQuadSet", "index", 4, limit, 4, (limit / 4) * 6},
  });
}

TEST_CASE("RuntimeSession: CADInterchange geometry limits: coordinate-only triangle sets") {
  constexpr int limit = kCadLimit;
  checkCadCapacity({
      CadCapacityCase{"TriangleSet", "", 3 * limit, 0, 3, 3 * limit},
      CadCapacityCase{"TriangleFanSet", "fanCount", limit + 2, 0, 3, 3 * limit},
      CadCapacityCase{"TriangleStripSet", "stripCount", limit + 2, 0, 3, 3 * limit},
  });
}

TEST_CASE("RuntimeSession: CADInterchange geometry limits: indexed triangle faces beyond the index limit") {
  constexpr int limit = kCadLimit;
  // A host must handle the face count independently of the file's
  // index and point limits. Exercise it with typed runtime geometry.
  checkCadCapacity({
      CadCapacityCase{"IndexedTriangleSet", "index", 3, 3 * limit, 3, 3 * limit, Topology::Triangles, true},
      CadCapacityCase{"IndexedTriangleFanSet", "index", 3, limit + 2, 3, 3 * limit, Topology::Triangles, true},
  });
}

TEST_CASE("RuntimeSession: CADInterchange geometry limits: strip and quad faces beyond the index limit") {
  constexpr int limit = kCadLimit;
  checkCadCapacity({
      CadCapacityCase{"IndexedTriangleStripSet", "index", 3, limit + 2, 3, 3 * limit, Topology::Triangles, true},
      CadCapacityCase{"IndexedQuadSet", "index", 4, 4 * limit, 4, 6 * limit, Topology::Triangles, true},
      CadCapacityCase{"QuadSet", "", 4 * limit, 0, 4, 6 * limit, Topology::Triangles, true},
  });
}

TEST_CASE("RuntimeSession: a ROUTE populates a spline before the next fraction") {
  const auto doc = x3d::codec::parseDocument(R"(<X3D profile='Full' version='4.0'><Scene>
    <ScalarInterpolator DEF='Source'/>
    <SplineScalarInterpolator DEF='Spline' key='0 0.5 1' keyValue=''/>
    <ROUTE fromNode='Source' fromField='keyValue_changed' toNode='Spline' toField='set_keyValue'/>
  </Scene></X3D>)");
  auto session = RuntimeSession::create(doc);
  REQUIRE(session->routes().routesAdded == 1);
  const auto source = session->scene().resolve("Source"), spline = session->scene().resolve("Spline");
  REQUIRE(source);
  REQUIRE(spline);
  auto &ctx = session->context();
  std::vector<double> outputTimes;
  ctx.observe(spline.get(), "value_changed",
      [&](const X3DExecutionContext::FieldEvent &event) { outputTimes.push_back(event.time); });
  const MFFloat values{1, 4, 9};
  ctx.postEvent(source.get(), "set_keyValue", values);
  session->tick(1);
  CHECK(std::any_cast<MFFloat>(findField(*spline, "keyValue")->get(*spline)) == values);
  CHECK(outputTimes.empty());
  ctx.postEvent(spline.get(), "set_fraction", SFFloat{0.5f});
  session->tick(2);
  CHECK(outputTimes == std::vector<double>{2});
  CHECK(std::any_cast<SFFloat>(findField(*spline, "value_changed")->get(*spline)) == 4);
}

TEST_CASE("RuntimeSession: routed easing remaps the fraction and preserves its timestamp") {
  const auto doc = x3d::codec::parseDocument(R"(<X3D profile='Full' version='4.0'><Scene>
    <TimeSensor DEF='Clock' cycleInterval='4' loop='true'/>
    <EaseInEaseOut DEF='Ease' key='0 0.5 1' easeInEaseOut='0 0 0 0.5 0 0'/>
    <ScalarInterpolator DEF='Value' key='0 0.5 1' keyValue='0 10 40'/>
    <ROUTE fromNode='Clock' fromField='fraction_changed' toNode='Ease' toField='set_fraction'/>
    <ROUTE fromNode='Ease' fromField='modifiedFraction_changed' toNode='Value' toField='set_fraction'/>
  </Scene></X3D>)");
  auto session = RuntimeSession::create(doc);
  REQUIRE(session->routes().routesAdded == 2);
  auto ease = session->scene().resolve("Ease"), value = session->scene().resolve("Value");
  REQUIRE(ease);
  REQUIRE(value);
  std::vector<double> times;
  session->context().observe(value.get(), "value_changed",
      [&](const X3DExecutionContext::FieldEvent &event) { times.push_back(event.time); });
  session->tick(0);
  times.clear();
  session->tick(3);
  // Local u=0.5 and ease-out=0.5 yield 1/3 inside the interval [0.5,1].
  CHECK(std::any_cast<SFFloat>(findField(*ease, "modifiedFraction_changed")->get(*ease)) ==
        doctest::Approx(2.0 / 3.0));
  CHECK(std::any_cast<SFFloat>(findField(*value, "value_changed")->get(*value)) ==
        doctest::Approx(20));
  CHECK(times == std::vector<double>{3});
}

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

TEST_CASE("RuntimeSession: the implicit snapshot waits for pending host writes") {
  SessionOptions options;
  options.standardRuntime = false;
  auto s = RuntimeSession::create(parse(), std::move(options));
  auto mover = s->scene().resolve("Mover");
  s->tick(0.0);
  REQUIRE(s->context().writeField(mover.get(), "translation", SFVec3f{4, 0, 0}) ==
          FieldWriteResult::Ok);
  CHECK(s->delta().added.empty());

  s->tick(1.0);
  const auto delta = s->delta();
  REQUIRE(delta.added.size() == 1);
  CHECK(s->extractor().item(delta.added.front()).worldTransform.m[12] == 4.0f);
  s->tick(2.0);
  CHECK(s->delta().updatedTransform.empty());
}

TEST_CASE("RuntimeSession: unattached writes never enter the render delta") {
  SessionOptions options;
  options.standardRuntime = false;
  auto s = RuntimeSession::create(parse(), std::move(options));
  s->fullSnapshot();
  {
    auto material = x3d::nodes::createX3DNode("Material");
    REQUIRE(s->context().writeField(material.get(), "diffuseColor", SFColor{1, 0, 0}) ==
            FieldWriteResult::Ok);
    CHECK_FALSE(s->context().hasPendingFieldChanges());
  }
  s->tick(0.0);
  CHECK(s->delta().updatedMaterial.empty());
}

TEST_CASE("RuntimeSession: equivalent to the low-level path, not a policy layer") {
  // Same document, both ways -- the session must add no behaviour of its own.
  auto s = RuntimeSession::create(parse());
  RenderDelta viaSession = s->fullSnapshot();

  X3DDocument doc = parse();
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(doc.scene);
  const BridgeResult bridge = ctx.buildFrom(doc.scene);
  extract::SceneExtractor ex(ctx, doc.scene);
  RenderDelta viaLowLevel = ex.fullSnapshot();

  CHECK(s->routes().routesAdded == bridge.routesAdded);
  CHECK(viaSession.added.size() == viaLowLevel.added.size());
  CHECK(s->extractor().itemCount() == ex.itemCount());
  CHECK(viaSession.cameraChanged == viaLowLevel.cameraChanged);
}

TEST_CASE("RuntimeSession: build order does NOT matter (buildFrom first is fine)") {
  // Pins the fact the session's doc comment asserts: the two builds write
  // disjoint state and commute. If this ever stops being true, the session's
  // "you cannot get the order wrong" claim becomes a requirement rather than
  // a convenience -- and this test is where that shows up.
  X3DDocument doc = parse();
  X3DExecutionContext ctx;
  ctx.buildFrom(doc.scene);      // REVERSED order...
  ctx.buildSceneGraph(doc.scene);
  extract::SceneExtractor ex(ctx, doc.scene);
  RenderDelta f0 = ex.fullSnapshot();

  auto s = RuntimeSession::create(parse()); // ...vs the session's order.
  RenderDelta ref = s->fullSnapshot();

  CHECK(f0.added.size() == ref.added.size());
  CHECK(ex.itemCount() == s->extractor().itemCount());
}

TEST_CASE("RuntimeSession: owns the document, so the scene outlives the caller's") {
  // The low-level path's real hazard: doc and ctx must outlive the extractor,
  // which holds references into both. The session takes ownership so a caller
  // cannot drop the document while the extractor still reads it.
  std::unique_ptr<RuntimeSession> s;
  {
    X3DDocument doc = parse();
    s = RuntimeSession::create(std::move(doc)); // caller's doc dies here.
  }
  RenderDelta f0 = s->fullSnapshot(); // still valid: the session owns it.
  CHECK(f0.added.size() == 1);
  CHECK(s->document().scene.rootNodes.size() == 4);
  CHECK((s->scene().resolve("Mover") != nullptr));
}

TEST_CASE("RuntimeSession: SessionOptions.assetResolver drives LoadSensor (§9)") {
  // A LoadSensor watching one ImageTexture. The session's default standard
  // runtime attaches the LoadSensorSystem; SessionOptions.assetResolver is the
  // byte oracle it resolves through. A Ready resolver → the success burst.
  const char *xml = R"X3D(<?xml version="1.0" encoding="UTF-8"?>
<X3D profile="Interchange" version="4.0">
  <Scene>
    <LoadSensor DEF="LS">
      <ImageTexture containerField="children" url='"a.png"'/>
    </LoadSensor>
  </Scene>
</X3D>)X3D";

  SessionOptions opts;
  opts.assetResolver = [](const std::string &, AssetKind) {
    return AssetResult::makeReady({});
  };
  auto s = RuntimeSession::create(
      x3d::codec::parseDocument(xml, x3d::codec::Encoding::XML), std::move(opts));
  s->tick(3.0);

  x3d::nodes::LoadSensor *ls = nullptr;
  for (auto &r : s->scene().rootNodes)
    if (auto *p = dynamic_cast<x3d::nodes::LoadSensor *>(r.get()))
      ls = p;
  REQUIRE((ls != nullptr));
  CHECK(ls->getIsLoaded());
  CHECK(ls->getLoadTime() == 3.0);
}

TEST_CASE("RuntimeSession: delta() totality is inherited, not re-implemented") {
  auto s = RuntimeSession::create(parse());

  // No fullSnapshot() first => delta() promotes to the baseline.
  RenderDelta first = s->delta();
  CHECK(first.added.size() == 1);

  // No tick() in between => empty, not a re-diff.
  RenderDelta second = s->delta();
  CHECK(second.added.empty());
  CHECK(second.updatedTransform.empty());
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

namespace {
class UnitRecordingBackend : public PhysicsBackend {
public:
  MassProperties mass;
  SFVec3f force{}, torque{};
  WorldHandle createWorld(const SFVec3f &) override { return 1; }
  BodyHandle addBody(WorldHandle, const ShapeDesc &, const MassProperties &m,
      bool, const SFVec3f &, const SFRotation &, const SFVec3f &, const SFVec3f &) override {
    mass = m; return 1;
  }
  ConstraintHandle addConstraint(WorldHandle, const ConstraintDesc &) override { return 1; }
  void applyForce(WorldHandle, BodyHandle, const SFVec3f &f, const SFVec3f &t) override {
    force = f; torque = t;
  }
  void setGravityFactor(WorldHandle, BodyHandle, float) override {}
  void getBodyVelocity(WorldHandle, BodyHandle, SFVec3f &l, SFVec3f &a) const override {
    l = {}; a = {};
  }
  void step(WorldHandle, double) override {}
  void getBodyTransform(WorldHandle, BodyHandle, SFVec3f &p, SFRotation &o) const override {
    p = {}; o = {0,0,1,0};
  }
};
}

TEST_CASE("UNIT runtime: PhysicsSystem receives kilograms and newtons") {
  auto doc = x3d::codec::parseDocument(R"(<X3D profile='Full' version='4.0'>
    <head><unit category='mass' name='g' conversionFactor='0.001'/>
    <unit category='force' name='scaledNewton' conversionFactor='2'/>
    <unit category='length' name='cm' conversionFactor='0.01'/></head>
    <Scene><RigidBodyCollection DEF='World' gravity='0 0 0'>
    <RigidBody containerField='bodies' mass='2000' forces='0 5 0' torques='0 0 100'>
    <CollidableShape containerField='geometry'><Shape containerField='shape'><Box size='100 100 100'/></Shape></CollidableShape>
    </RigidBody></RigidBodyCollection></Scene></X3D>)");
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(doc.scene);
  auto backend = std::make_shared<UnitRecordingBackend>();
  PhysicsSystem physics(backend);
  physics.attach(doc.scene.resolve("World").get(), ctx);
  physics.step(0, ctx); physics.step(0.02, ctx);
  CHECK(backend->mass.mass == doctest::Approx(2));
  CHECK(backend->force.y == doctest::Approx(10));
  CHECK(backend->torque.z == doctest::Approx(2));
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

TEST_CASE("Session: deferred asset Inline cycles retain source ancestry") {
  for (bool mutual : {false, true}) {
    unsigned loads = 0;
    const auto resolvers = x3d::codec::assetResolversFrom(
        [&](const std::string &url, AssetKind) {
          ++loads;
          // Avoid making a broken implementation expensive in this test.
          if (loads > 8) return AssetResult::makeFailed();
          const auto target = mutual && url == "memory://cave/a.x3d"
              ? "b.x3d" : "sub/../a.x3d";
          const std::string body =
              "<X3D profile='Full' version='4.0'><Scene>"
              "<Shape><Box/></Shape><Inline DEF='Again' load='false' url='&quot;" +
              std::string(target) + "&quot;'/></Scene></X3D>";
          return AssetResult::makeReady({body.begin(), body.end()});
        });
    auto doc = x3d::codec::parseDocument(R"(
      <X3D profile='Full' version='4.0'><Scene>
        <Inline DEF='Start' load='false' url='"a.x3d"'/>
        <Inline DEF='Sibling' load='false' url='"a.x3d"'/>
      </Scene></X3D>)", x3d::codec::Encoding::XML, "memory://cave",
      resolvers.proto, resolvers.inlineScene);
    SessionOptions options;
    options.inlineResolver = resolvers.inlineScene;
    options.baseUrl = "memory://cave";
    auto session = RuntimeSession::create(std::move(doc), options);
    for (int tick = 0; tick < 6; ++tick) {
      // Enable every newly arrived deferred Inline, including in child scenes.
      x3d::runtime::detail::forEachNode(session->scene(), [&](X3DNode *node) {
        if (node->nodeTypeName() == "Inline")
          CHECK(session->context().writeField(node, "load", true) == FieldWriteResult::Ok);
      });
      session->tick(tick);
    }
    CHECK(loads == (mutual ? 4 : 2)); // independent siblings both load normally
    CHECK(session->fullSnapshot().added.size() == (mutual ? 4 : 2));
    REQUIRE(session->context().writeField(session->scene().resolve("Start").get(), "load", false) == FieldWriteResult::Ok);
    session->tick(7);
    REQUIRE(session->context().writeField(session->scene().resolve("Start").get(), "load", true) == FieldWriteResult::Ok);
    session->tick(8);
    CHECK(loads == (mutual ? 5 : 3)); // unloading doesn't permanently blacklist a URL
  }
}

namespace {
// A host fetch: Pending until the test "delivers" a url's bytes.
struct PendingFetches {
  std::map<std::string, std::string> delivered;
  std::map<std::string, unsigned> asked;
  AssetResolver resolver() {
    return [this](const std::string &url, AssetKind) {
      ++asked[url];
      const auto it = delivered.find(url);
      if (it == delivered.end()) return AssetResult::makePending();
      return AssetResult::makeReady({it->second.begin(), it->second.end()});
    };
  }
};
} // namespace

TEST_CASE("Session: GeoLOD loads the tenth URL of every tile from its document base") {
  const std::string base = "memory://terrain";
  const std::string directory = base + "/country";
  const std::string tileScene =
      "<X3D version='4.0' profile='Interchange'><head>"
      "<component name='Navigation' level='2'/></head><Scene>";
  std::vector<std::string> requests;
  std::vector<std::string> expected;
  std::string lod = "<GeoLOD DEF='Terrain' geoSystem='&quot;GC&quot;' range='10'";
  const std::pair<const char *, const char *> fields[] = {
      {"rootUrl", "root"}, {"child1Url", "bottom-left"}, {"child2Url", "bottom-right"},
      {"child3Url", "top-left"}, {"child4Url", "top-right"}};
  for (const auto &[field, name] : fields) {
    lod += " " + std::string(field) + "='";
    for (int index = 1; index <= 10; ++index) {
      const std::string relative = std::string(name) + "-" + std::to_string(index) + ".x3d";
      lod += "&quot;" + relative + "&quot; ";
      expected.push_back(directory + "/" + relative);
    }
    lod += "'";
  }
  lod += "/>";
  bool rootPending = true;
  bool childPending = true;
  const auto resolvers = x3d::codec::assetResolversFrom(
      [&](const std::string &url, AssetKind kind) {
        CHECK(kind == AssetKind::Inline);
        if (url == directory + "/terrain.x3d") {
          const auto document = "<X3D version='4.0' profile='Interchange'><head>"
              "<component name='Geospatial' level='1'/><component name='Navigation' level='2'/>"
              "</head><Scene>" + lod + "</Scene></X3D>";
          return AssetResult::makeReady({document.begin(), document.end()});
        }
        requests.push_back(url);
        if (!url.starts_with(directory + "/")) return AssetResult::makeFailed();
        if ((rootPending && url.ends_with("root-9.x3d")) ||
            (childPending && url.ends_with("top-right-9.x3d")))
          return AssetResult::makePending();
        if (url.ends_with("-1.x3d") || url.ends_with("-2.x3d")) {
          const std::string extra = url.ends_with("-1.x3d")
              ? "<component name='Scripting' level='1'/>"
              : "<component name='Navigation' level='3'/>";
          const auto document = "<X3D version='4.0' profile='Interchange'><head>" +
              extra + "</head><Scene><Shape><Sphere/></Shape></Scene></X3D>";
          return AssetResult::makeReady({document.begin(), document.end()});
        }
        if (url.ends_with("-10.x3d")) {
          const auto nameStart = directory.size() + 1;
          const auto name = url.substr(nameStart, url.rfind("-10.x3d") - nameStart);
          const auto document = tileScene + "<Shape DEF='" + name +
              "'><Box/></Shape></Scene></X3D>";
          return AssetResult::makeReady({document.begin(), document.end()});
        }
        if (url.ends_with("-8.x3d")) return AssetResult::makeReady({'<'});
        return AssetResult::makeFailed();
      });
  auto doc = x3d::codec::parseDocument(R"(<X3D version="4.0" profile="Full"><Scene>
    <Viewpoint DEF="Eye" position="0 0 30"/><Inline url='"country/terrain.x3d"'/>
    </Scene></X3D>)", x3d::codec::Encoding::XML, base, resolvers.proto, resolvers.inlineScene);
  REQUIRE(doc.scene.expandedInlineScenes.size() == 1);
  const auto terrain = doc.scene.expandedInlineScenes.begin()->second->resolve("Terrain");
  REQUIRE(terrain);
  SessionOptions options;
  options.inlineResolver = resolvers.inlineScene;
  options.baseUrl = base;
  auto session = RuntimeSession::create(std::move(doc), options);
  struct TileEvent {
    std::string field;
    double time;
    std::size_t value;
    bool operator==(const TileEvent &) const = default;
  };
  std::vector<TileEvent> events;
  const auto listener = session->context().addNodeFieldWriteListener(
      terrain.get(), [&](const X3DExecutionContext::FieldEvent &event) {
        if (event.field == "children")
          events.push_back({"children", event.time, std::any_cast<const MFNode &>(event.value).size()});
        if (event.field == "level_changed")
          events.push_back({"level_changed", event.time,
                            static_cast<std::size_t>(std::any_cast<SFInt32>(event.value))});
      });
  const auto visibleTiles = [&] {
    std::vector<std::string> names;
    const auto *lodNode = dynamic_cast<const x3d::nodes::GeoLOD *>(terrain.get());
    REQUIRE(lodNode);
    for (const auto &group : lodNode->getChildren()) {
      const auto *tile = dynamic_cast<const x3d::nodes::Group *>(group.get());
      REQUIRE(tile);
      REQUIRE(tile->getChildren().size() == 1);
      names.push_back(tile->getChildren().front()->getDEF());
    }
    return names;
  };
  session->tick(0);
  CHECK(session->fullSnapshot().added.empty());
  std::string initialRequests;
  for (const auto &request : requests) initialRequests += request + " ";
  CAPTURE(initialRequests);
  CHECK(requests == std::vector<std::string>(expected.begin(), expected.begin() + 9));
  const auto &warnings = session->document().inlineWarnings;
  REQUIRE(warnings.size() == 2);
  for (const auto &warning : warnings) {
    CHECK(warning.resource.reason == ResourceDiagnostic::Reason::CapabilityMismatch);
    CHECK(warning.resource.nodeType == "GeoLOD");
    CHECK(warning.resource.nodeDEF == "Terrain");
    CHECK(warning.resource.sourceUrl == directory);
    CHECK(warning.resource.field == "rootUrl");
  }

  rootPending = false;
  requests.clear();
  events.clear();
  session->tick(1);
  CHECK(requests == std::vector<std::string>{expected[8], expected[9]});
  CHECK(session->fullSnapshot().added.size() == 1);
  CHECK(events == std::vector<TileEvent>{{"children", 1, 1}, {"level_changed", 1, 0}});
  REQUIRE(session->context().writeField(session->scene().resolve("Eye").get(), "position",
                                       SFVec3f{0, 0, 0}) == FieldWriteResult::Ok);
  requests.clear();
  events.clear();
  session->tick(2);
  CHECK(requests == std::vector<std::string>(expected.begin() + 10, expected.end() - 1));
  CHECK(session->fullSnapshot().added.size() == 1);
  REQUIRE(warnings.size() == 10);
  for (std::size_t i = 0; i < std::size(fields); ++i) {
    CHECK(warnings[i * 2].resource.field == fields[i].first);
    CHECK(warnings[i * 2].resource.url == std::string(fields[i].second) + "-1.x3d");
    CHECK(warnings[i * 2 + 1].resource.field == fields[i].first);
    CHECK(warnings[i * 2 + 1].resource.url == std::string(fields[i].second) + "-2.x3d");
  }
  requests.clear();
  session->tick(3);
  CHECK(requests == std::vector<std::string>{expected[48]});
  CHECK(warnings.size() == 10);
  CHECK(events.empty());
  childPending = false;
  requests.clear();
  session->tick(4);
  CHECK(requests == std::vector<std::string>{expected[48], expected[49]});
  CHECK(session->fullSnapshot().added.size() == 4);
  CHECK(events == std::vector<TileEvent>{{"children", 4, 4}, {"level_changed", 4, 1}});
  const std::vector<std::string> nearTiles{"bottom-left", "bottom-right", "top-left", "top-right"};
  CHECK(visibleTiles() == nearTiles);
  REQUIRE(session->context().writeField(session->scene().resolve("Eye").get(), "position",
                                       SFVec3f{0, 0, 30}) == FieldWriteResult::Ok);
  events.clear();
  requests.clear();
  session->tick(5);
  CHECK(events == std::vector<TileEvent>{{"children", 5, 1}, {"level_changed", 5, 0}});
  CHECK(requests.empty());
  CHECK(session->fullSnapshot().added.size() == 1);
  REQUIRE(session->context().writeField(terrain.get(), "visible", false) == FieldWriteResult::Ok);
  REQUIRE(session->context().writeField(session->scene().resolve("Eye").get(), "position",
                                       SFVec3f{0, 0, 0}) == FieldWriteResult::Ok);
  events.clear();
  session->tick(6);
  CHECK(requests == std::vector<std::string>(expected.begin() + 10, expected.end()));
  CHECK(events == std::vector<TileEvent>{{"children", 6, 4}, {"level_changed", 6, 1}});
  CHECK(visibleTiles() == nearTiles);
  CHECK(session->fullSnapshot().added.empty());
  session->context().removeListener(listener);
}

TEST_CASE("Session: nested deferred Inline uses its containing profile through fallback") {
  PendingFetches host;
  const std::string base = "memory://w/";
  host.delivered[base + "parent.x3d"] = R"(<X3D profile="Interchange" version="4.0">
    <head><component name="Networking" level="3"/></head><Scene><Inline DEF="Deferred" load="false" url='"high.x3d" "allowed.x3d" "surplus.x3d"'/></Scene>
    </X3D>)";
  host.delivered[base + "high.x3d"] =
      R"(<X3D profile="Interactive" version="4.0"><Scene><Shape><Sphere/></Shape></Scene></X3D>)";
  const auto resolvers = x3d::codec::assetResolversFrom(host.resolver());
  auto doc = x3d::codec::parseDocument(R"(<X3D profile="Full" version="4.0"><Scene>
      <Inline DEF="Parent" url='"parent.x3d"'/></Scene></X3D>)",
      x3d::codec::Encoding::XML, "memory://w", resolvers.proto, resolvers.inlineScene);
  CHECK(host.asked[base + "high.x3d"] == 0);
  SessionOptions options;
  options.inlineResolver = resolvers.inlineScene;
  options.baseUrl = "memory://w";
  auto session = RuntimeSession::create(std::move(doc), options);
  REQUIRE(session->scene().expandedInlineScenes.size() == 1);
  const auto &parent = *session->scene().expandedInlineScenes.begin()->second;
  const auto deferred = parent.resolve("Deferred");
  REQUIRE(deferred);
  REQUIRE(session->context().writeField(deferred.get(), "load", true) == FieldWriteResult::Ok);
  session->tick(0);
  REQUIRE(session->scene().pendingInlines.size() == 1);
  CHECK(session->fullSnapshot().added.empty());
  const auto &warnings = session->document().inlineWarnings;
  REQUIRE_FALSE(warnings.empty());
  CHECK(std::ranges::all_of(warnings, [](const auto &warning) {
    return warning.resource.reason == ResourceDiagnostic::Reason::CapabilityMismatch &&
           warning.resource.url == "high.x3d" && warning.inlineDEF == "Deferred";
  }));
  const auto warningCount = warnings.size();
  session->tick(1);
  CHECK(warnings.size() == warningCount);
  CHECK(host.asked[base + "high.x3d"] == 1);
  CHECK(host.asked[base + "allowed.x3d"] >= 2);
  CHECK(host.asked[base + "surplus.x3d"] == 0);
  host.delivered[base + "allowed.x3d"] =
      R"(<X3D profile="Interchange" version="4.0"><Scene><Shape><Box/></Shape></Scene></X3D>)";
  session->tick(2);
  CHECK(session->scene().pendingInlines.empty());
  CHECK(session->fullSnapshot().added.size() == 1);
  CHECK(warnings.size() == warningCount);
  CHECK(host.asked[base + "surplus.x3d"] == 0);
}

TEST_CASE("Session: a pending EXTERNPROTO attaches silently and keeps its live identity") {
  const std::string base = "memory://world";
  const std::string implementation = R"(<X3D profile='Interchange' version='4.0'><Scene>
    <ProtoDeclare name='Item'><ProtoInterface>
      <field name='position' type='SFVec3f' accessType='inputOutput' value='1 1 1'/>
      <field name='gain' type='SFFloat' accessType='inputOutput' value='2'/>
      <field name='reported' type='SFVec3f' accessType='outputOnly'/>
    </ProtoInterface><ProtoBody>
      <Transform><IS><connect nodeField='scale_changed' protoField='reported'/>
        <connect nodeField='translation' protoField='position'/></IS>
        <Shape><Box/></Shape>
      </Transform>
    </ProtoBody></ProtoDeclare>
  </Scene></X3D>)";
  bool arrived = false;
  unsigned requests = 0;
  unsigned misses = 0;
  AssetResolver assets = [&](const std::string &url, AssetKind kind) {
    CHECK(kind == AssetKind::ExternProto);
    if (url == base + "/missing.x3d") {
      ++misses;
      return AssetResult::makeFailed();
    }
    CHECK(url == base + "/library.x3d");
    ++requests;
    if (!arrived) return AssetResult::makePending();
    return AssetResult::makeReady({implementation.begin(), implementation.end()});
  };
  const auto loaders = x3d::codec::assetResolversFrom(assets);
  const std::string world = R"(<X3D profile='Interchange' version='4.0'>
    <head><component name='Networking' level='3'/></head><Scene>
      <ExternProtoDeclare name='External' url='"missing.x3d#Item" "library.x3d#Item"'>
        <field name='position' accessType='inputOutput' type='SFVec3f'/>
        <field name='gain' accessType='inputOutput' type='SFFloat'/>
        <field name='reported' accessType='outputOnly' type='SFVec3f'/>
      </ExternProtoDeclare>
      <ProtoInstance DEF='Waiting' name='External'>
        <fieldValue name='position' value='7 8 9'/>
      </ProtoInstance>
      <Group DEF='Copies'><ProtoInstance USE='Waiting'/></Group>
      <Transform DEF='Sink'/>
      <ROUTE fromNode='Waiting' fromField='reported' toNode='Sink' toField='set_translation'/>
    </Scene></X3D>)";
  auto loaded = x3d::codec::loadDocument(world, x3d::codec::Encoding::XML, base,
                                        loaders.proto, loaders.inlineScene);
  REQUIRE(loaded.status == x3d::codec::LoadResult::Status::Pending);
  SessionOptions options;
  options.assetResolver = assets;
  auto session = RuntimeSession::create(std::move(loaded.document), options);
  const auto waiting = session->scene().resolve("Waiting");
  REQUIRE(waiting);
  const auto identity = session->idOf(waiting);
  const auto sink = std::dynamic_pointer_cast<x3d::nodes::Transform>(session->scene().resolve("Sink"));
  REQUIRE(sink);
  unsigned outputEvents = 0;
  auto &ctx = session->context();
  const auto listener = ctx.observe(waiting.get(), "reported", [&](const auto &) { ++outputEvents; });
  CHECK(std::any_cast<SFVec3f>(ctx.authorFields().getValue(*waiting, "reported")) == SFVec3f{});
  CHECK(std::any_cast<SFVec3f>(ctx.authorFields().getValue(*waiting, "position")) == SFVec3f{7, 8, 9});
  CHECK(std::any_cast<float>(ctx.authorFields().getValue(*waiting, "gain")) == 0);
  session->tick(0);
  CHECK(requests == 2);
  CHECK(session->fullSnapshot().added.empty());
  CHECK(outputEvents == 0);

  arrived = true;
  session->tick(1);
  CHECK(requests == 3);
  const auto active = std::dynamic_pointer_cast<x3d::nodes::Transform>(session->scene().resolve("Waiting"));
  REQUIRE(active);
  CHECK(session->nodeById(identity) == active.get());
  CHECK(active->getScale() == SFVec3f{1, 1, 1});
  CHECK(active->getTranslation() == SFVec3f{7, 8, 9});
  CHECK(std::any_cast<float>(ctx.authorFields().getValue(*active, "gain")) == 2);
  const auto copies = std::dynamic_pointer_cast<x3d::nodes::Group>(session->scene().resolve("Copies"));
  REQUIRE(copies);
  CHECK(copies->getChildren() == MFNode{active});
  CHECK(session->fullSnapshot().added.size() == 2);
  CHECK(outputEvents == 0);
  CHECK(sink->getTranslation() == SFVec3f{});
  CHECK(session->scene().pendingExternProtos.empty());

  REQUIRE(ctx.postEvent(active.get(), "scale", SFVec3f{4, 5, 6}) == FieldWriteResult::Ok);
  session->tick(2);
  CHECK(outputEvents == 1);
  CHECK(sink->getTranslation() == SFVec3f{4, 5, 6});
  CHECK(requests == 3);
  CHECK(misses == 1);
  CHECK(ctx.removeListener(listener));

  arrived = false;
  auto removable = x3d::codec::loadDocument(world, x3d::codec::Encoding::XML, base,
                                           loaders.proto, loaders.inlineScene);
  REQUIRE(removable.status == x3d::codec::LoadResult::Status::Pending);
  auto cancelled = RuntimeSession::create(std::move(removable.document), options);
  const auto removed = cancelled->scene().resolve("Waiting");
  REQUIRE(removed);
  auto &cancelCtx = cancelled->context();
  REQUIRE(cancelCtx.removeRootNode(cancelled->scene(), cancelled->scene().resolve("Copies").get()));
  REQUIRE(cancelCtx.removeRootNode(cancelled->scene(), removed.get()));
  const auto before = requests;
  cancelled->tick(0);
  CHECK(requests == before);
  CHECK(cancelled->scene().pendingExternProtos.empty());
  CHECK(cancelled->fullSnapshot().added.empty());
}

TEST_CASE("Session: an Inline stays active while its EXTERNPROTO attaches in scope") {
  const std::string base = "memory://project";
  const auto childUrl = base + "/sub/child.x3d";
  const auto libraryUrl = base + "/sub/library.x3d";
  const std::string child = R"(<X3D profile='Interchange' version='4.0'>
    <head><component name='Networking' level='3'/></head><Scene>
      <ExternProtoDeclare name='External' url='"library.x3d#Item"'>
        <field name='position' type='SFVec3f' accessType='inputOutput'/>
        <field name='gain' type='SFFloat' accessType='inputOutput'/>
        <field name='reported' type='SFVec3f' accessType='outputOnly'/>
      </ExternProtoDeclare>
      <Shape DEF='Ready'><Box/></Shape>
      <ProtoInstance DEF='Waiting' name='External'>
        <fieldValue name='position' value='7 8 9'/>
      </ProtoInstance>
      <Transform DEF='ChildSink'/>
      <ROUTE fromNode='Waiting' fromField='reported' toNode='ChildSink' toField='set_translation'/>
      <EXPORT localDEF='Waiting'/>
    </Scene></X3D>)";
  const std::string library = R"(<X3D profile='Interchange' version='4.0'><Scene>
    <ProtoDeclare name='Item'><ProtoInterface>
      <field name='position' type='SFVec3f' accessType='inputOutput' value='1 1 1'/>
      <field name='gain' type='SFFloat' accessType='inputOutput' value='2'/>
      <field name='reported' type='SFVec3f' accessType='outputOnly'/>
    </ProtoInterface><ProtoBody><Transform>
      <IS><connect nodeField='scale_changed' protoField='reported'/>
        <connect nodeField='translation' protoField='position'/></IS>
      <Shape><Sphere/></Shape>
    </Transform></ProtoBody></ProtoDeclare>
  </Scene></X3D>)";
  unsigned childRequests = 0;
  unsigned libraryRequests = 0;
  bool arrived = false;
  const auto loaders = x3d::codec::assetResolversFrom([&](const std::string &url, AssetKind kind) {
    if (url == childUrl) {
      CHECK(kind == AssetKind::Inline);
      ++childRequests;
      return AssetResult::makeReady({child.begin(), child.end()});
    }
    CHECK(url == libraryUrl);
    CHECK(kind == AssetKind::ExternProto);
    ++libraryRequests;
    if (!arrived) return AssetResult::makePending();
    return AssetResult::makeReady({library.begin(), library.end()});
  }, x3d::codec::Encoding::Unknown, {}, x3d::codec::InlineExternProtos::Defer);
  const std::string world = R"(<X3D profile='Full' version='4.0'><Scene>
    <Inline DEF='Child' url='"sub/child.x3d"'/>
    <IMPORT inlineDEF='Child' importedDEF='Waiting' AS='Imported'/>
    <Transform DEF='RootSink'/>
    <ROUTE fromNode='Imported' fromField='reported' toNode='RootSink' toField='set_translation'/>
  </Scene></X3D>)";
  auto doc = x3d::codec::parseDocument(world, x3d::codec::Encoding::XML, base,
                                       loaders.proto, loaders.inlineScene);
  REQUIRE(doc.scene.expandedInlineScenes.size() == 1);
  const auto inlineNode = doc.scene.resolve("Child");
  REQUIRE(inlineNode);
  const auto scope = doc.scene.expandedInlineScenes.at(inlineNode);
  const auto ready = scope->resolve("Ready");
  const auto childSink = std::dynamic_pointer_cast<x3d::nodes::Transform>(scope->resolve("ChildSink"));
  REQUIRE(ready);
  REQUIRE(childSink);
  SessionOptions options;
  options.inlineResolver = loaders.inlineScene;
  auto session = RuntimeSession::create(std::move(doc), options);
  const auto pending = session->scene().resolve("Imported");
  REQUIRE(pending);
  CHECK(pending == scope->resolve("Waiting"));
  const auto identity = session->idOf(pending);
  const auto readyId = session->idOf(ready);
  REQUIRE(identity);
  REQUIRE(readyId);
  const auto rootSink = std::dynamic_pointer_cast<x3d::nodes::Transform>(session->scene().resolve("RootSink"));
  REQUIRE(rootSink);
  unsigned events = 0;
  auto &ctx = session->context();
  const auto listener = ctx.observe(pending.get(), "reported", [&](const auto &) { ++events; });
  CHECK(std::any_cast<SFVec3f>(ctx.authorFields().getValue(*pending, "reported")) == SFVec3f{});
  CHECK(std::any_cast<SFVec3f>(ctx.authorFields().getValue(*pending, "position")) == SFVec3f{7, 8, 9});
  CHECK(std::any_cast<float>(ctx.authorFields().getValue(*pending, "gain")) == 0);
  session->tick(0);
  CHECK(session->fullSnapshot().added.size() == 1);
  CHECK(childRequests == 1);
  CHECK(libraryRequests == 2);
  arrived = true;
  session->tick(1);
  const auto active = std::dynamic_pointer_cast<x3d::nodes::Transform>(session->scene().resolve("Imported"));
  REQUIRE(active);
  CHECK(scope->resolve("Waiting") == active);
  CHECK(session->nodeById(identity) == active.get());
  CHECK(session->nodeById(readyId) == ready.get());
  CHECK(active->getScale() == SFVec3f{1, 1, 1});
  CHECK(active->getTranslation() == SFVec3f{7, 8, 9});
  CHECK(std::any_cast<float>(ctx.authorFields().getValue(*active, "gain")) == 2);
  CHECK(events == 0);
  CHECK(rootSink->getTranslation() == SFVec3f{});
  CHECK(childSink->getTranslation() == SFVec3f{});
  CHECK(session->fullSnapshot().added.size() == 2);
  REQUIRE(ctx.postEvent(active.get(), "scale", SFVec3f{4, 5, 6}) == FieldWriteResult::Ok);
  session->tick(2);
  CHECK(events == 1);
  CHECK(rootSink->getTranslation() == SFVec3f{4, 5, 6});
  CHECK(childSink->getTranslation() == SFVec3f{4, 5, 6});
  CHECK(childRequests == 1);
  CHECK(libraryRequests == 3);
  CHECK(ctx.removeListener(listener));
  REQUIRE(ctx.writeField(inlineNode.get(), "load", false) == FieldWriteResult::Ok);
  session->tick(3);
  CHECK(session->fullSnapshot().added.empty());
  CHECK(session->nodeById(identity) == nullptr);

  arrived = false;
  auto removable = x3d::codec::parseDocument(world, x3d::codec::Encoding::XML, base,
                                             loaders.proto, loaders.inlineScene);
  auto cancelled = RuntimeSession::create(std::move(removable), options);
  const auto childToUnload = cancelled->scene().resolve("Child");
  REQUIRE(childToUnload);
  REQUIRE(cancelled->context().writeField(childToUnload.get(), "load", false) == FieldWriteResult::Ok);
  const auto before = libraryRequests;
  cancelled->tick(0);
  CHECK(libraryRequests == before);
  CHECK(cancelled->fullSnapshot().added.empty());
}

TEST_CASE("Session: a pending EXTERNPROTO attaches inside each active PROTO body") {
  const std::string base = "memory://project";
  const std::string world = R"(<X3D profile='Full' version='4.0'><Scene>
    <ProtoDeclare name='Outer'><ProtoInterface>
      <field name='status' type='SFVec3f' accessType='outputOnly'/>
    </ProtoInterface><ProtoBody>
      <ExternProtoDeclare name='External' url='"library.x3d#Item"'>
        <field name='position' type='SFVec3f' accessType='inputOutput'/>
        <field name='gain' type='SFFloat' accessType='inputOutput'/>
        <field name='reported' type='SFVec3f' accessType='outputOnly'/>
      </ExternProtoDeclare>
      <Group><Transform DEF='Sink'/><ProtoInstance DEF='Waiting' name='External'>
        <fieldValue name='position' value='7 8 9'/>
        <IS><connect nodeField='reported' protoField='status'/></IS>
      </ProtoInstance></Group>
      <ROUTE fromNode='Waiting' fromField='reported' toNode='Sink' toField='set_translation'/>
    </ProtoBody></ProtoDeclare>
    <ProtoInstance DEF='First' name='Outer'/>
    <ProtoInstance DEF='Second' name='Outer'/>
  </Scene></X3D>)";
  const std::string library = R"(<X3D profile='Full' version='4.0'><Scene>
    <ProtoDeclare name='Item'><ProtoInterface>
      <field name='position' type='SFVec3f' accessType='inputOutput' value='1 1 1'/>
      <field name='gain' type='SFFloat' accessType='inputOutput' value='2'/>
      <field name='reported' type='SFVec3f' accessType='outputOnly'/>
    </ProtoInterface><ProtoBody><Transform>
      <IS><connect nodeField='scale_changed' protoField='reported'/>
        <connect nodeField='translation' protoField='position'/></IS>
    </Transform></ProtoBody></ProtoDeclare>
  </Scene></X3D>)";
  bool arrived = false;
  AssetResolver asset = [&](const std::string &url, AssetKind kind) {
    CHECK(url == base + "/library.x3d");
    CHECK(kind == AssetKind::ExternProto);
    if (!arrived) return AssetResult::makePending();
    return AssetResult::makeReady({library.begin(), library.end()});
  };
  const auto loaders = x3d::codec::assetResolversFrom(asset);
  auto loaded = x3d::codec::loadDocument(world, x3d::codec::Encoding::XML, base,
                                        loaders.proto, loaders.inlineScene);
  REQUIRE(loaded.status == x3d::codec::LoadResult::Status::Pending);
  REQUIRE(loaded.document.scene.canResumeExternProtos());
  SessionOptions options;
  options.assetResolver = asset;
  auto session = RuntimeSession::create(std::move(loaded.document), options);
  const auto first = std::dynamic_pointer_cast<x3d::nodes::Group>(session->scene().resolve("First"));
  const auto second = std::dynamic_pointer_cast<x3d::nodes::Group>(session->scene().resolve("Second"));
  REQUIRE(first);
  REQUIRE(second);
  REQUIRE(first->getChildren().size() == 2);
  REQUIRE(second->getChildren().size() == 2);
  const auto firstPending = first->getChildren()[1];
  const auto secondPending = second->getChildren()[1];
  const auto firstId = session->idOf(firstPending);
  const auto secondId = session->idOf(secondPending);
  CHECK(firstId != secondId);
  CHECK_FALSE(session->scene().resolve("Waiting"));
  auto &ctx = session->context();
  unsigned events = 0;
  const auto listener = ctx.observe(firstPending.get(), "reported", [&](const auto &) { ++events; });
  unsigned outerEvents = 0;
  const auto outerBefore = ctx.observe(first.get(), "status", [&](const auto &) { ++outerEvents; });
  CHECK(std::any_cast<SFVec3f>(ctx.authorFields().getValue(*firstPending, "reported")) == SFVec3f{});
  CHECK(std::any_cast<SFVec3f>(ctx.authorFields().getValue(*firstPending, "position")) == SFVec3f{7, 8, 9});
  CHECK(std::any_cast<float>(ctx.authorFields().getValue(*firstPending, "gain")) == 0);

  arrived = true;
  session->tick(0);
  const auto firstActive = std::dynamic_pointer_cast<x3d::nodes::Transform>(first->getChildren()[1]);
  const auto secondActive = std::dynamic_pointer_cast<x3d::nodes::Transform>(second->getChildren()[1]);
  REQUIRE(firstActive);
  REQUIRE(secondActive);
  CHECK(session->nodeById(firstId) == firstActive.get());
  CHECK(session->nodeById(secondId) == secondActive.get());
  CHECK(firstActive->getScale() == SFVec3f{1, 1, 1});
  CHECK(firstActive->getTranslation() == SFVec3f{7, 8, 9});
  CHECK(std::any_cast<float>(ctx.authorFields().getValue(*firstActive, "gain")) == 2);
  CHECK(events == 0);
  CHECK(outerEvents == 0);
  const auto outerAfter = ctx.observe(first.get(), "status", [&](const auto &) { ++outerEvents; });
  const auto firstSink = std::dynamic_pointer_cast<x3d::nodes::Transform>(first->getChildren()[0]);
  const auto secondSink = std::dynamic_pointer_cast<x3d::nodes::Transform>(second->getChildren()[0]);
  REQUIRE(firstSink);
  REQUIRE(secondSink);
  CHECK(firstSink->getTranslation() == SFVec3f{});
  CHECK(secondSink->getTranslation() == SFVec3f{});
  REQUIRE(ctx.postEvent(firstActive.get(), "scale", SFVec3f{4, 5, 6}) == FieldWriteResult::Ok);
  session->tick(1);
  CHECK(events == 1);
  CHECK(outerEvents == 2);
  CHECK(firstSink->getTranslation() == SFVec3f{4, 5, 6});
  CHECK(secondSink->getTranslation() == SFVec3f{});
  CHECK(ctx.removeListener(listener));
  CHECK(ctx.removeListener(outerBefore));
  CHECK(ctx.removeListener(outerAfter));
}

TEST_CASE("Session: one PROTO input initializes and updates both IS targets") {
  auto doc = x3d::codec::parseDocument(R"(<X3D profile='Full' version='4.0'><Scene>
    <ProtoDeclare name='Pair'><ProtoInterface>
      <field name='position' type='SFVec3f' accessType='inputOutput' value='1 2 3'/>
    </ProtoInterface><ProtoBody><Group>
      <Transform><IS><connect nodeField='translation' protoField='position'/></IS></Transform>
      <Transform><IS><connect nodeField='translation' protoField='position'/></IS></Transform>
    </Group></ProtoBody></ProtoDeclare>
    <Transform DEF='Driver'/>
    <ProtoInstance name='Pair' DEF='Both'><fieldValue name='position' value='4 5 6'/></ProtoInstance>
    <ROUTE fromNode='Driver' fromField='translation_changed' toNode='Both' toField='set_position'/>
  </Scene></X3D>)");
  auto session = RuntimeSession::create(std::move(doc), {});
  const auto pair = std::dynamic_pointer_cast<x3d::nodes::Group>(session->scene().resolve("Both"));
  const auto driver = session->scene().resolve("Driver");
  REQUIRE(pair);
  REQUIRE(driver);
  REQUIRE(pair->getChildren().size() == 2);
  const auto first = std::dynamic_pointer_cast<x3d::nodes::Transform>(pair->getChildren()[0]);
  const auto second = std::dynamic_pointer_cast<x3d::nodes::Transform>(pair->getChildren()[1]);
  REQUIRE(first);
  REQUIRE(second);
  CHECK(first->getTranslation() == SFVec3f{4, 5, 6});
  CHECK(second->getTranslation() == SFVec3f{4, 5, 6});
  REQUIRE(session->context().postEvent(driver.get(), "translation", SFVec3f{7, 8, 9}) == FieldWriteResult::Ok);
  session->tick(0);
  CHECK(first->getTranslation() == SFVec3f{7, 8, 9});
  CHECK(second->getTranslation() == SFVec3f{7, 8, 9});
}

TEST_CASE("Session: a pending first body node attaches the enclosing PROTO silently") {
  const std::string base = "memory://project";
  const std::string world = R"(<X3D profile='Full' version='4.0'><Scene>
    <ExternProtoDeclare name='External' url='"missing.x3d#Item" "library.x3d#Item"'>
      <field name='position' type='SFVec3f' accessType='inputOutput'/>
      <field name='reported' type='SFVec3f' accessType='outputOnly'/>
    </ExternProtoDeclare>
    <ProtoDeclare name='Inner'><ProtoInterface>
      <field name='offset' type='SFVec3f' accessType='inputOutput' value='1 2 3'/>
      <field name='status' type='SFVec3f' accessType='outputOnly'/>
    </ProtoInterface><ProtoBody>
      <ProtoInstance DEF='Private' name='External'><IS>
        <connect nodeField='position' protoField='offset'/>
        <connect nodeField='reported' protoField='status'/>
      </IS></ProtoInstance>
    </ProtoBody></ProtoDeclare>
    <ProtoDeclare name='Outer'><ProtoInterface>
      <field name='location' type='SFVec3f' accessType='inputOutput' value='4 5 6'/>
      <field name='localGain' type='SFFloat' accessType='inputOutput' value='2'/>
      <field name='result' type='SFVec3f' accessType='outputOnly'/>
    </ProtoInterface><ProtoBody>
      <ProtoInstance name='Inner'><IS>
        <connect nodeField='offset' protoField='location'/>
        <connect nodeField='status' protoField='result'/>
      </IS></ProtoInstance>
      <Shape DEF='Peer'><Box/></Shape>
    </ProtoBody></ProtoDeclare>
    <ProtoInstance DEF='Waiting' name='Outer'><fieldValue name='location' value='7 8 9'/></ProtoInstance>
    <Group DEF='Copies'><ProtoInstance USE='Waiting'/></Group>
    <Transform DEF='Sink'/>
    <ROUTE fromNode='Waiting' fromField='result' toNode='Sink' toField='set_translation'/>
  </Scene></X3D>)";
  const std::string library = R"(<X3D profile='Full' version='4.0'><Scene>
    <ProtoDeclare name='Item'><ProtoInterface>
      <field name='position' type='SFVec3f' accessType='inputOutput' value='-1 -2 -3'/>
      <field name='reported' type='SFVec3f' accessType='outputOnly'/>
    </ProtoInterface><ProtoBody><Transform>
      <IS><connect nodeField='scale_changed' protoField='reported'/>
        <connect nodeField='translation' protoField='position'/></IS>
      <Shape><Sphere/></Shape>
    </Transform></ProtoBody></ProtoDeclare>
  </Scene></X3D>)";
  unsigned missing = 0;
  unsigned requests = 0;
  bool arrived = false;
  AssetResolver asset = [&](const std::string &url, AssetKind kind) {
    CHECK(kind == AssetKind::ExternProto);
    if (url == base + "/missing.x3d") {
      ++missing;
      return AssetResult::makeFailed();
    }
    CHECK(url == base + "/library.x3d");
    ++requests;
    if (!arrived) return AssetResult::makePending();
    return AssetResult::makeReady({library.begin(), library.end()});
  };
  const auto loaders = x3d::codec::assetResolversFrom(asset);
  auto loaded = x3d::codec::loadDocument(world, x3d::codec::Encoding::XML, base,
                                        loaders.proto, loaders.inlineScene);
  REQUIRE(loaded.status == x3d::codec::LoadResult::Status::Pending);
  REQUIRE(loaded.document.scene.canResumeExternProtos());
  REQUIRE(loaded.document.scene.protoPeerPlacements.empty());
  SessionOptions options;
  options.assetResolver = asset;
  auto session = RuntimeSession::create(std::move(loaded.document), options);
  const auto placeholder = session->scene().resolve("Waiting");
  const auto copies = std::dynamic_pointer_cast<x3d::nodes::Group>(session->scene().resolve("Copies"));
  const auto sink = std::dynamic_pointer_cast<x3d::nodes::Transform>(session->scene().resolve("Sink"));
  REQUIRE(placeholder);
  REQUIRE(copies);
  REQUIRE(sink);
  const auto id = session->idOf(placeholder);
  REQUIRE(id);
  auto &ctx = session->context();
  CHECK(std::any_cast<SFVec3f>(ctx.authorFields().getValue(*placeholder, "location")) == SFVec3f{7, 8, 9});
  CHECK(std::any_cast<float>(ctx.authorFields().getValue(*placeholder, "localGain")) == 2);
  CHECK(std::any_cast<SFVec3f>(ctx.authorFields().getValue(*placeholder, "result")) == SFVec3f{});
  unsigned events = 0;
  const auto observer = ctx.observe(placeholder.get(), "result", [&](const auto &) { ++events; });
  session->tick(0);
  CHECK(requests == 2);
  CHECK(missing == 1);
  CHECK(session->fullSnapshot().added.empty());

  arrived = true;
  session->tick(1);
  const auto active = std::dynamic_pointer_cast<x3d::nodes::Transform>(session->scene().resolve("Waiting"));
  REQUIRE(active);
  CHECK(requests == 3);
  CHECK(missing == 1);
  CHECK(session->nodeById(id) == active.get());
  CHECK(copies->getChildren() == MFNode{active});
  CHECK_FALSE(session->scene().resolve("Private"));
  CHECK(active->getTranslation() == SFVec3f{7, 8, 9});
  CHECK(active->getScale() == SFVec3f{1, 1, 1});
  CHECK(std::any_cast<float>(ctx.authorFields().getValue(*active, "localGain")) == 2);
  CHECK(session->scene().protoPeerPlacements.size() == 1);
  CHECK(session->fullSnapshot().added.size() == 2);
  CHECK(events == 0);
  CHECK(sink->getTranslation() == SFVec3f{});
  REQUIRE(ctx.postEvent(active.get(), "scale", SFVec3f{3, 4, 5}) == FieldWriteResult::Ok);
  session->tick(2);
  CHECK(events == 1);
  CHECK(sink->getTranslation() == SFVec3f{3, 4, 5});
  CHECK(ctx.removeListener(observer));
}

TEST_CASE("Session: an EXTERNPROTO rejects an ancestor after eager or deferred resolution") {
  bool defer = false;
  SUBCASE("available during parse") {}
  SUBCASE("available during a tick") { defer = true; }
  const std::string base = "memory://project";
  const auto aUrl = base + "/library/a.x3d";
  const auto bUrl = base + "/library/b.x3d";
  const auto leafUrl = base + "/library/leaf.x3d";
  const std::string a = R"(<X3D profile='Full' version='4.0'><Scene>
    <ExternProtoDeclare name='Bridge' url='"b.x3d#Other"'/>
    <ProtoDeclare name='Model'><ProtoBody><Group>
      <Shape><Box/></Shape><ProtoInstance DEF='Private' name='Bridge'/>
    </Group></ProtoBody></ProtoDeclare>
  </Scene></X3D>)";
  const std::string b = R"(<X3D profile='Full' version='4.0'><Scene>
    <ExternProtoDeclare name='Repeated' url='"./a.x3d" "leaf.x3d#Leaf"'/>
    <ProtoDeclare name='Other'><ProtoBody>
      <ProtoInstance name='Repeated'/>
    </ProtoBody></ProtoDeclare>
  </Scene></X3D>)";
  const std::string leaf = R"(<X3D profile='Full' version='4.0'><Scene>
    <ProtoDeclare name='Leaf'><ProtoBody><Shape><Sphere/></Shape></ProtoBody></ProtoDeclare>
  </Scene></X3D>)";
  unsigned aRequests = 0;
  unsigned bRequests = 0;
  unsigned leafRequests = 0;
  bool arrived = !defer;
  const AssetResolver asset = [&](const std::string &url, AssetKind kind) {
    CHECK(kind == AssetKind::ExternProto);
    if (url == aUrl) {
      ++aRequests;
      return AssetResult::makeReady({a.begin(), a.end()});
    }
    if (url == bUrl) {
      ++bRequests;
      if (!arrived) return AssetResult::makePending();
      return AssetResult::makeReady({b.begin(), b.end()});
    }
    CHECK(url == leafUrl);
    ++leafRequests;
    return AssetResult::makeReady({leaf.begin(), leaf.end()});
  };
  const auto loaders = x3d::codec::assetResolversFrom(asset);
  const std::string world = R"(<X3D profile='Full' version='4.0'><Scene>
    <ExternProtoDeclare name='Entry' url='"library/a.x3d#Model"'/>
    <ProtoInstance DEF='Instance' name='Entry'/>
  </Scene></X3D>)";
  auto loaded = x3d::codec::loadDocument(world, x3d::codec::Encoding::XML, base,
                                        loaders.proto, loaders.inlineScene);
  REQUIRE(loaded.status == (defer ? x3d::codec::LoadResult::Status::Pending
                                  : x3d::codec::LoadResult::Status::Ok));
  if (defer) REQUIRE(loaded.document.scene.canResumeExternProtos());
  SessionOptions options;
  options.assetResolver = asset;
  auto session = RuntimeSession::create(std::move(loaded.document), options);
  const auto root = std::dynamic_pointer_cast<x3d::nodes::Group>(session->scene().resolve("Instance"));
  REQUIRE(root);
  REQUIRE(root->getChildren().size() == 2);
  const auto childId = session->idOf(root->getChildren()[1]);
  REQUIRE(childId);
  if (defer) CHECK(session->fullSnapshot().added.size() == 1);
  arrived = true;
  session->tick(0);
  REQUIRE(root->getChildren().size() == 2);
  CHECK(root->getChildren()[1]->nodeTypeName() == "Shape");
  CHECK(session->nodeById(childId) == root->getChildren()[1].get());
  CHECK(session->scene().expandedSources.size() == 2);
  CHECK(session->fullSnapshot().added.size() == 2);
  CHECK(aRequests == (defer ? 2 : 1)); // eager parse reuses bytes for the repeated declaration
  CHECK(bRequests == (defer ? 2 : 1));
  CHECK(leafRequests == 1);
  const auto &warnings = session->document().protoWarnings;
  REQUIRE(warnings.size() == 1);
  CHECK(warnings.front().resource.reason == ResourceDiagnostic::Reason::Cycle);
  CHECK(warnings.front().resource.url == aUrl);
  const auto report = validate(session->document());
  CHECK(std::ranges::any_of(report.diagnostics, [&](const auto &diagnostic) {
    return diagnostic.category == DiagnosticCategory::Proto && diagnostic.severity == DiagnosticSeverity::Error &&
           diagnostic.resource && diagnostic.resource->reason == ResourceDiagnostic::Reason::Cycle &&
           diagnostic.resource->url == aUrl;
  }));
}

TEST_CASE("Session: a pending Inline loads on the tick its bytes arrive") {
  PendingFetches host;
  const auto resolvers = x3d::codec::assetResolversFrom(host.resolver());
  auto doc = x3d::codec::parseDocument(R"(
    <X3D profile='Full' version='4.0'><Scene>
      <Inline DEF='A' url='"a.x3d"'/>
      <Shape><InlineGeometry url='"g.x3d"'/></Shape>
    </Scene></X3D>)", x3d::codec::Encoding::XML, "memory://w",
    resolvers.proto, resolvers.inlineScene);
  // Pending is not a failure: no warning, and the nodes are listed as pending.
  CHECK(doc.inlineWarnings.empty());
  CHECK(doc.scene.pendingInlines.size() == 2);
  SessionOptions options;
  options.inlineResolver = resolvers.inlineScene;
  options.baseUrl = "memory://w";
  auto session = RuntimeSession::create(std::move(doc), options);
  session->tick(0);
  session->tick(0.1);
  CHECK(session->fullSnapshot().added.empty());
  CHECK(host.asked["memory://w/a.x3d"] <= 3); // the parse, then once per tick

  host.delivered["memory://w/a.x3d"] =
      "<X3D profile='Full' version='4.0'><Scene><Shape><Box/></Shape>"
      "<Inline DEF='B' url='\"b.x3d\"'/></Scene></X3D>";
  session->tick(0.2);
  CHECK(session->fullSnapshot().added.size() == 1); // the Box; b.x3d is pending
  CHECK(session->scene().pendingInlines.size() == 2); // B and the InlineGeometry

  host.delivered["memory://w/b.x3d"] =
      "<X3D profile='Full' version='4.0'><Scene><Shape><Sphere/></Shape></Scene></X3D>";
  host.delivered["memory://w/g.x3d"] =
      "<X3D profile='Full' version='4.0'><Scene><Shape><Cone/></Shape></Scene></X3D>";
  session->tick(0.3);
  CHECK(session->fullSnapshot().added.size() == 3);
  CHECK(session->scene().pendingInlines.empty());
  CHECK(session->document().inlineWarnings.empty());
  const auto askedA = host.asked["memory://w/a.x3d"];
  session->tick(0.4);
  CHECK(host.asked["memory://w/a.x3d"] == askedA); // loaded: no more requests
}

TEST_CASE("Session: a pending Inline that fails reports once and is not asked again") {
  unsigned asked = 0;
  bool fail = false;
  SessionOptions options;
  const auto resolvers = x3d::codec::assetResolversFrom(
      [&](const std::string &, AssetKind) {
        ++asked;
        return fail ? AssetResult::makeFailed() : AssetResult::makePending();
      });
  options.inlineResolver = resolvers.inlineScene;
  options.baseUrl = "memory://w";
  auto session = RuntimeSession::create(x3d::codec::parseDocument(
      "<X3D profile='Full' version='4.0'><Scene><Inline url='\"a.x3d\"'/></Scene></X3D>",
      x3d::codec::Encoding::XML, "memory://w", resolvers.proto, resolvers.inlineScene),
      options);
  session->tick(0);
  fail = true;
  session->tick(1);
  CHECK(session->document().inlineWarnings.size() == 1);
  CHECK(session->scene().pendingInlines.empty());
  const unsigned before = asked;
  session->tick(2);
  session->tick(3);
  CHECK(asked == before);
}

TEST_CASE("Session: LoadSensor stays active while nested Inline content is pending") {
  PendingFetches host;
  host.delivered["memory://w/a.x3d"] =
      "<X3D profile='Full' version='4.0'><Scene>"
      "<Inline url='\"b.x3d\"'/></Scene></X3D>";
  const auto resolvers = x3d::codec::assetResolversFrom(host.resolver());
  SessionOptions options;
  options.inlineResolver = resolvers.inlineScene;
  options.assetResolver = host.resolver();
  options.baseUrl = "memory://w";
  auto session = RuntimeSession::create(x3d::codec::parseDocument(R"(
    <X3D profile='Full' version='4.0'><Scene>
      <LoadSensor DEF='Sensor'><Inline url='"a.x3d"'/></LoadSensor>
    </Scene></X3D>)", x3d::codec::Encoding::XML, "memory://w",
    resolvers.proto, resolvers.inlineScene), options);
  auto *sensor = dynamic_cast<x3d::nodes::LoadSensor *>(session->scene().resolve("Sensor").get());
  REQUIRE(sensor);
  session->tick(0);
  session->tick(0.1);
  CHECK(sensor->getIsActive());
  CHECK_FALSE(sensor->getIsLoaded());
  host.delivered["memory://w/b.x3d"] =
      "<X3D profile='Full' version='4.0'><Scene><Shape><Box/></Shape></Scene></X3D>";
  session->tick(0.2);
  session->tick(0.3);
  CHECK(sensor->getIsLoaded());
  CHECK_FALSE(sensor->getIsActive());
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

namespace {
// Counts steps; one dynamic body at a fixed pose.
class StepCountingBackend : public UnitRecordingBackend {
public:
  int steps = 0;
  double lastDt = 0;
  void step(WorldHandle, double dt) override { ++steps; lastDt = dt; }
};

class NodeCountingSystem : public System {
public:
  std::vector<std::string> *log;
  std::string name;
  int nodes = 0;
  NodeCountingSystem(std::vector<std::string> *l, std::string n) : log(l), name(std::move(n)) {}
  void attach(X3DNode *, X3DExecutionContext &) override { ++nodes; }
  void update(double, X3DExecutionContext &) override { log->push_back(name); }
};

const char *kPhysicsScene = R"(<X3D profile='Full' version='4.0'><Scene>
  <Transform DEF='Visual'><Shape><Box/></Shape></Transform>
  <RigidBodyCollection DEF='World'>
    <RigidBody DEF='Body' containerField='bodies'>
      <CollidableShape DEF='Coll' containerField='geometry'><Shape containerField='shape'><Box/></Shape></CollidableShape>
    </RigidBody>
  </RigidBodyCollection>
  <CollisionSensor><CollisionCollection containerField='collider'>
    <CollidableShape USE='Coll' containerField='collidables'/>
  </CollisionCollection></CollisionSensor>
</Scene></X3D>)";
} // namespace

TEST_CASE("Physics session: SessionOptions::physics attaches and steps on the configured clock") {
  auto backend = std::make_shared<StepCountingBackend>();
  SessionOptions options;
  options.physics.backend = backend;
  options.physics.fixedStep = 1.0 / 240;
  auto s = RuntimeSession::create(x3d::codec::parseDocument(kPhysicsScene), options);
  REQUIRE(s->physics());
  CHECK(s->physics()->bodyCount() == 1);
  CHECK(s->physics()->fixedStep() == doctest::Approx(1.0 / 240));
  s->tick(0);
  s->tick(1.0 / 60);
  CHECK(s->physics()->lastSubstepCount() == 4);
  CHECK(backend->steps == 4);
  CHECK(backend->lastDt == doctest::Approx(1.0 / 240));
  const auto *body = dynamic_cast<const x3d::nodes::RigidBody *>(s->scene().resolve("Body").get());
  REQUIRE(body);
  CHECK(s->physics()->bodyState(*body).has_value());
  CHECK_FALSE(s->physics()->bodyState(x3d::nodes::RigidBody{}).has_value());

  // maxSubsteps caps a long tick; maxFrame caps the time it integrates.
  SessionOptions capped;
  capped.physics.backend = std::make_shared<StepCountingBackend>();
  capped.physics.maxSubsteps = 2;
  auto c = RuntimeSession::create(x3d::codec::parseDocument(kPhysicsScene), capped);
  c->tick(0);
  c->tick(0.2);
  CHECK(c->physics()->lastSubstepCount() == 2);
  SessionOptions framed;
  framed.physics.backend = std::make_shared<StepCountingBackend>();
  framed.physics.maxFrame = 0.06;
  auto f = RuntimeSession::create(x3d::codec::parseDocument(kPhysicsScene), framed);
  f->tick(0);
  f->tick(10);
  CHECK(f->physics()->lastSubstepCount() == 3);

  SessionOptions bad;
  bad.physics.backend = std::make_shared<StepCountingBackend>();
  bad.physics.fixedStep = 0;
  CHECK_THROWS_AS((void)RuntimeSession::create(x3d::codec::parseDocument(kPhysicsScene), bad),
                  std::invalid_argument);

  CHECK_FALSE(RuntimeSession::create(x3d::codec::parseDocument(kPhysicsScene))->physics());
  SessionOptions noBodies;
  noBodies.physics.backend = std::make_shared<StepCountingBackend>();
  CHECK_FALSE(RuntimeSession::create(x3d::codec::parseDocument(kScene), noBodies)->physics());
}

TEST_CASE("Physics session: host systems attach to every node and tick last, in order") {
  std::vector<std::string> log;
  auto first = std::make_shared<NodeCountingSystem>(&log, "first");
  auto second = std::make_shared<NodeCountingSystem>(&log, "second");
  SessionOptions options;
  options.systems = {first, nullptr, second};
  auto s = RuntimeSession::create(x3d::codec::parseDocument(kScene), options);
  CHECK(first->nodes > 0);
  CHECK(first->nodes == second->nodes);
  s->tick(0);
  REQUIRE(log.size() >= 2);
  CHECK(log[0] == "first");
  CHECK(log[1] == "second");
}

TEST_CASE("Physics session: collision geometry is not rendered unless proxies are asked for") {
  auto plain = RuntimeSession::create(x3d::codec::parseDocument(kPhysicsScene));
  const auto frame = plain->fullSnapshot();
  REQUIRE(frame.added.size() == 1);
  CHECK(plain->extractor().item(frame.added[0]).role == RenderItem::Role::Visual);

  SessionOptions options;
  options.meshOptions.emitCollisionProxies = true;
  auto debug = RuntimeSession::create(x3d::codec::parseDocument(kPhysicsScene), options);
  const auto all = debug->fullSnapshot();
  int visual = 0, proxies = 0;
  for (auto id : all.added)
    (debug->extractor().item(id).role == RenderItem::Role::Visual ? visual : proxies)++;
  CHECK(visual == 1);
  CHECK(proxies == 2); // under the RigidBody and under the CollisionSensor's collider

  // A CollidableShape placed in the transformation hierarchy draws (§37.4.3).
  auto placed = RuntimeSession::create(x3d::codec::parseDocument(R"(<X3D profile='Full' version='4.0'><Scene>
    <Transform><CollidableShape><Shape containerField='shape'><Sphere/></Shape></CollidableShape></Transform>
    </Scene></X3D>)"));
  const auto placedFrame = placed->fullSnapshot();
  REQUIRE(placedFrame.added.size() == 1);
  CHECK(placed->extractor().item(placedFrame.added[0]).role == RenderItem::Role::Visual);
}
