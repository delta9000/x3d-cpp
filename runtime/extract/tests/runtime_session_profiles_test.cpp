#include "RuntimeSession.hpp"
#include "doctest/doctest.h"
#include "X3DParse.hpp"
#include "Validate.hpp"
#include "x3d/nodes/DirectionalLight.hpp"
#include "x3d/nodes/HAnimHumanoid.hpp"
#include "x3d/nodes/HAnimJoint.hpp"
#include "x3d/nodes/HAnimSite.hpp"

#include <algorithm>
#include <any>
#include <array>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

using namespace x3d::runtime;
using namespace x3d::runtime::extract;
using namespace x3d::core;

TEST_SUITE_BEGIN("runtime_session_profiles");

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
    REQUIRE(validate(doc).diagnostics.empty());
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
    REQUIRE(validation.diagnostics.empty());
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
  CHECK(increased.front().severity == DiagnosticSeverity::Warning);
  CHECK(increased.front().message == "Full allows eight simultaneous lights per presentation layer, found 9");
  // The static validator still observes the provable lower bound across LOD choices.
  CHECK(validate(session->document()).diagnostics.empty());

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

TEST_SUITE_END();
