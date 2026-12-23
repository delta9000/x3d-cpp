#include "doctest/doctest.h"
// Range-warning collection: validateRanges() per node + collectRangeWarnings()
// walk over the node graph. Surfaces out-of-range values the lenient read path
// keeps (the owed "+ warnings" half of the lenient-read policy).
#include "X3DRangeValidate.hpp"

#include "x3d/nodes/Appearance.hpp"
#include "x3d/nodes/Group.hpp"
#include "x3d/nodes/Material.hpp"
#include "x3d/nodes/FontStyle.hpp"
#include "x3d/nodes/OrthoViewpoint.hpp"
#include "x3d/nodes/Viewpoint.hpp"
#include "x3d/nodes/TextureProjectorParallel.hpp"
#include "x3d/nodes/GeoCoordinate.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include "x3d/nodes/Shape.hpp"
#include "x3d/nodes/SpotLight.hpp"
#include "X3DParse.hpp"

#include <algorithm>
#include <any>
#include <cmath>
#include <numbers>
#include <stdexcept>
#include <memory>
#include <string>
#include <vector>

using namespace x3d::core;
using namespace x3d::nodes;
using x3d::runtime::collectRangeWarnings;

static bool checkCode(const std::shared_ptr<X3DNode> &node, const std::string &code) {
  const auto ds = collectRangeWarnings(*node);
  return std::any_of(ds.begin(), ds.end(),
                     [&](const auto &d) { return d.detail.find(code) != std::string::npos; });
}

TEST_CASE("range warnings: OrthoViewpoint fieldOfView arity and extent order") {
  for (size_t n : {3u, 5u}) {
    auto ortho = std::make_shared<OrthoViewpoint>();
    ortho->setFieldOfView(std::vector<float>(n, 1.f));
    CHECK(checkCode(ortho, "FOV_TUPLE_ARITY"));
  }
  auto ortho = std::make_shared<OrthoViewpoint>();
  ortho->setFieldOfView(std::vector<float>{2, 0, 1, 1});
  CHECK(checkCode(ortho, "FOV_EXTENT_ORDER"));
  CHECK(x3d::runtime::range_detail::orthoFieldOfView4(*ortho).has_value());
}

TEST_CASE("range warnings: TextureProjectorParallel fieldOfView extent order") {
  auto projector = std::make_shared<TextureProjectorParallel>();
  projector->setFieldOfView(SFVec4f{2, 0, 1, 1});
  CHECK(checkCode(projector, "FOV_EXTENT_ORDER"));
  projector->setFieldOfView(SFVec4f{0, 0, 1, 1});
  CHECK(collectRangeWarnings(*projector).empty());
}

TEST_CASE("range warnings: GeoCoordinate geoSystem tokens") {
  auto geo = std::make_shared<GeoCoordinate>();
  geo->setGeoSystemUnchecked({"UTM", "Z10", "S"});
  CHECK(collectRangeWarnings(*geo).empty());
  geo->setGeoSystemUnchecked({"UTM", "Z10", "N"});
  CHECK(checkCode(geo, "GEOSYSTEM_TOKEN"));
  geo->setGeoSystemUnchecked({"garbage"});
  CHECK(checkCode(geo, "GEOSYSTEM_TOKEN"));
  geo->setGeoSystemUnchecked({"GD", "WE"});
  CHECK(collectRangeWarnings(*geo).empty());
}

TEST_CASE("range warnings: Material specularColor out of range is reported directly and through a Shape") {
  // (a) a Material with an out-of-range specularColor component reports it.
  auto mat = std::make_shared<Material>();
  SFColor bad;
  bad.r = 1.5f;
  bad.g = 0.0f;
  bad.b = 0.0f;
  mat->setSpecularColorUnchecked(bad); // lenient write keeps it
  std::vector<RangeDiagnostic> own;
  mat->validateRanges(own);
  CHECK((own.size() == 1));
  CHECK((!own.empty() && own[0].nodeType == "Material"));
  CHECK((!own.empty() && own[0].fieldName == "specularColor"));
  CHECK((!own.empty() &&
        own[0].detail.find("must be at most 1") != std::string::npos));

  // (b) nested: Shape -> appearance -> material; collectRangeWarnings finds it.
  auto shape = std::make_shared<Shape>();
  auto app = std::make_shared<Appearance>();
  app->setMaterial(mat);
  shape->setAppearance(app);
  auto all = collectRangeWarnings(*shape);
  CHECK((all.size() == 1));
  CHECK((!all.empty() && all[0].fieldName == "specularColor"));
}

TEST_CASE("range warnings: an in-range Material yields nothing") {
  // (c) an in-range node yields nothing.
  auto clean = std::make_shared<Material>();
  std::vector<RangeDiagnostic> none;
  clean->validateRanges(none);
  CHECK((none.empty()));
}

TEST_CASE("range warnings: an out-of-range document fills X3DDocument rangeWarnings") {
  // (d) front-door: a document with an out-of-range value populates
  //     X3DDocument.rangeWarnings.
  const std::string xml =
      "<X3D profile='Interchange' version='4.0'><Scene>"
      "<Shape><Appearance><Material specularColor='1.5 0 0'/></Appearance>"
      "</Shape></Scene></X3D>";
  auto doc = x3d::codec::parseDocument(xml);
  CHECK((!doc.rangeWarnings.empty()));
  CHECK((!doc.rangeWarnings.empty() &&
        doc.rangeWarnings[0].fieldName == "specularColor"));
}

TEST_CASE("range warnings: an in-range document yields no warnings") {
  // (e) an in-range document yields an empty channel.
  const std::string ok =
      "<X3D profile='Interchange' version='4.0'><Scene>"
      "<Shape><Appearance><Material specularColor='0.5 0 0'/></Appearance>"
      "</Shape></Scene></X3D>";
  CHECK((x3d::codec::parseDocument(ok).rangeWarnings.empty()));
}

TEST_CASE("range warnings: SpotLight cone angles use the declared unit and exact half-pi limit") {
  const auto document = [](std::string_view unit, std::string_view angles) {
    return x3d::codec::parseDocument("<X3D profile='Immersive' version='4.0'>" +
        std::string(unit) + "<Scene><SpotLight DEF='Lamp' " + std::string(angles) + "/></Scene></X3D>");
  };
  constexpr std::string_view degrees =
      "<head><unit category='angle' name='degree' conversionFactor='0.017453292519943295'/></head>";

  CHECK(document("", "beamWidth='1.5707963267948966' cutOffAngle='1.5707963267948966'")
            .rangeWarnings.empty());
  CHECK(document(degrees, "beamWidth='45' cutOffAngle='90'").rangeWarnings.empty());
  CHECK(document(degrees, "").rangeWarnings.empty());
  CHECK(document(degrees, "beamWidth='90'").rangeWarnings.empty());
  CHECK(document(degrees, "cutOffAngle='90'").rangeWarnings.empty());
  const auto classic = x3d::codec::parseDocument(
      "#X3D V4.0 utf8\nPROFILE Immersive\nUNIT angle degree 0.017453292519943295\n"
      "SpotLight { beamWidth 45 cutOffAngle 90 }", x3d::codec::Encoding::ClassicVRML);
  const auto json = x3d::codec::parseDocument(
      R"({"X3D":{"@profile":"Immersive","@version":"4.0","head":{"unit":[{"@category":"angle",)"
      R"("@name":"degree","@conversionFactor":0.017453292519943295}]},)"
      R"("Scene":{"-children":[{"SpotLight":{"@beamWidth":45,"@cutOffAngle":90}}]}}})",
      x3d::codec::Encoding::JSON);
  for (const auto *doc : {&classic, &json}) {
    REQUIRE(doc->head.units.size() == 1);
    REQUIRE(doc->scene.rootNodes.size() == 1);
    CHECK(doc->scene.rootNodes.front()->nodeTypeName() == "SpotLight");
    CHECK(doc->rangeWarnings.empty());
  }

  for (const auto &unboundPair : {
           std::pair<std::string_view, std::string_view>{"", "beamWidth='1.5707965' cutOffAngle='0'"},
           {degrees, "beamWidth='-1' cutOffAngle='91'"},
           {degrees, "beamWidth='0' cutOffAngle='-1'"}}) {
    // Not a structured binding: CAPTURE and lambdas capture these (clang 14).
    const auto &unit = unboundPair.first;
    const auto &angles = unboundPair.second;
    CAPTURE(angles);
    const auto warnings = document(unit, angles).rangeWarnings;
    REQUIRE(warnings.size() == 2);
    CHECK(warnings[0].fieldName == "beamWidth");
    CHECK(warnings[1].fieldName == "cutOffAngle");
    CHECK(warnings[0].defName == "Lamp");
    CHECK(warnings[1].defName == "Lamp");
  }
}

TEST_CASE("SpotLight typed setters accept the inclusive half-pi limit") {
  SpotLight lamp;
  constexpr float limit = std::numbers::pi_v<float> / 2.0f;
  const float above = std::nextafter(limit, 2.0f);
  CHECK_NOTHROW(lamp.setBeamWidth(limit));
  CHECK_NOTHROW(lamp.setCutOffAngle(limit));
  CHECK(lamp.getBeamWidth() == limit);
  CHECK(lamp.getCutOffAngle() == limit);
  CHECK(collectRangeWarnings(lamp).empty());
  for (const float invalid : {0.0f, -0.01f, above}) {
    CAPTURE(invalid);
    CHECK_THROWS_AS(lamp.setBeamWidth(invalid), std::out_of_range);
    CHECK_THROWS_AS(lamp.setCutOffAngle(invalid), std::out_of_range);
    CHECK(lamp.getBeamWidth() == limit);
    CHECK(lamp.getCutOffAngle() == limit);
  }
}

TEST_CASE("range warnings: a cyclic node graph terminates") {
  // (f) a cyclic node graph (a Group reachable from itself, as a USE of an
  //     ancestor produces) must not recurse forever. Regression: the walk had
  //     no cycle guard and stack-overflowed on such corpus files.
  auto g = std::make_shared<Group>();
  FieldInfo *childrenSet = nullptr;
  for (const FieldInfo &f : g->fields()) {
    if (f.x3dName == "children" && f.set) {
      std::vector<std::shared_ptr<X3DNode>> kids{g}; // self-reference -> cycle
      f.set(*g, std::any(kids));
      childrenSet = const_cast<FieldInfo *>(&f);
      break;
    }
  }
  std::vector<RangeDiagnostic> cyc;
  collectRangeWarnings(*g, cyc); // must terminate, not stack-overflow
  CHECK((cyc.empty()));
  // Break the self-cycle before g goes out of scope (caught by ASan/LSan
  // under the san preset).
  if (childrenSet)
    childrenSet->set(*g, std::any(std::vector<std::shared_ptr<X3DNode>>{}));
}

TEST_CASE("range warnings: a doubling USE DAG is walked once per node") {
  // 64 Groups, each holding the next one twice (as sibling USEs do): 2^64
  // paths to the leaf Shape. Its one bad value is reported once.
  auto mat = std::make_shared<Material>();
  SFColor bad;
  bad.r = 1.5f;
  bad.g = 0.0f;
  bad.b = 0.0f;
  mat->setSpecularColorUnchecked(bad);
  auto app = std::make_shared<Appearance>();
  app->setMaterial(mat);
  auto shape = std::make_shared<Shape>();
  shape->setAppearance(app);
  std::shared_ptr<X3DNode> next = shape;
  for (int i = 0; i < 64; ++i) {
    auto g = std::make_shared<Group>();
    g->setChildren({next, next});
    next = g;
  }
  const auto all = collectRangeWarnings(*next);
  REQUIRE((all.size() == 1));
  CHECK((all[0].fieldName == "specularColor"));
  // Across roots too: a node USEd from two roots is reported once.
  std::vector<RangeDiagnostic> roots;
  collectRangeWarnings(std::vector<std::shared_ptr<X3DNode>>{shape, next}, roots);
  CHECK((roots.size() == 1));
}

TEST_CASE("geoSystem validation accepts spec tokens on every geospatial node") {
  const std::vector<std::string> names = {
      "GeoCoordinate", "GeoElevationGrid", "GeoLOD", "GeoLocation", "GeoOrigin",
      "GeoPositionInterpolator", "GeoProximitySensor", "GeoTouchSensor",
      "GeoTransform", "GeoViewpoint"};
  auto hasWarning = [](const X3DNode &node) {
    const auto diagnostics = collectRangeWarnings(node);
    return std::any_of(diagnostics.begin(), diagnostics.end(), [](const auto &d) {
      return d.detail.find("GEOSYSTEM_TOKEN") != std::string::npos;
    });
  };
  for (const auto &name : names) {
    auto node = createX3DNode(name);
    REQUIRE(node);
    for (const auto &f : node->fields()) if (f.x3dName == "geoSystem") {
      f.set(*node, std::any(MFString{"GD", "AA", "longitude_first", "WGS84"}));
      CHECK_FALSE(hasWarning(*node));
      f.set(*node, std::any(MFString{"invalid"}));
      CHECK(hasWarning(*node));
    }
  }
  auto geo = std::make_shared<GeoCoordinate>();
  for (const auto &tokens : {MFString{"GDC", "latitude_first"},
                             MFString{"GCC"}, MFString{"WM"},
                             MFString{"UTM", "Z10", "S", "AA", "easting_first"}}) {
    geo->setGeoSystemUnchecked(tokens);
    CHECK_FALSE(hasWarning(*geo));
  }
  geo->setGeoSystemUnchecked({"UTM", "Z10", "N"});
  CHECK(hasWarning(*geo));
  geo->setGeoSystemUnchecked({"UTM", "Z61"});
  CHECK(hasWarning(*geo));
  geo->setGeoSystemUnchecked({"UTM"});
  CHECK(hasWarning(*geo));
}

TEST_CASE("range warnings: exclusive UOM bounds are checked and name the DEF") {
  // Sphere.radius is (0,inf); Viewpoint.fieldOfView is (0,3.1416).
  const std::string xml =
      "<X3D profile='Immersive' version='4.0'><Scene>"
      "<Shape><Sphere DEF='Ball' radius='0'/></Shape>"
      "<Viewpoint fieldOfView='3.1416'/>"
      "</Scene></X3D>";
  const auto doc = x3d::codec::parseDocument(xml);
  std::vector<std::string> messages;
  messages.reserve(doc.rangeWarnings.size());
  for (const auto &d : doc.rangeWarnings) messages.push_back(d.message());
  CHECK(std::find(messages.begin(), messages.end(),
                  "Sphere.radius: radius is 0, must be greater than 0 (DEF 'Ball', line 1)") !=
        messages.end());
  CHECK(std::find(messages.begin(), messages.end(),
                  "Viewpoint.fieldOfView: fieldOfView is 3.1416, must be less than 3.1416 (line 1)") !=
        messages.end());

  // The typed setter enforces the same bounds; the reflection write keeps the
  // authored value.
  auto vp = createX3DNode("Viewpoint");
  auto &typed = dynamic_cast<Viewpoint &>(*vp);
  CHECK_THROWS_AS(typed.setFieldOfView(0.0f), std::out_of_range);
  CHECK_NOTHROW(typed.setFieldOfView(0.5f));
  CHECK_NOTHROW(typed.setFieldOfViewUnchecked(0.0f));
  CHECK(typed.getFieldOfView() == 0.0f);

  const std::string inRange =
      "<X3D profile='Immersive' version='4.0'><Scene>"
      "<Shape><Sphere radius='0.001'/></Shape><Viewpoint fieldOfView='3.14'/>"
      "</Scene></X3D>";
  CHECK(x3d::codec::parseDocument(inRange).rangeWarnings.empty());
}

TEST_CASE("range warnings: FontStyle justify round-trips token by token") {
  const auto doc = x3d::codec::parseDocument(
      "<X3D profile='Immersive' version='4.0'><Scene><Shape><Text>"
      "<FontStyle DEF='F' justify='\"MIDDLE\" \"BEGIN\"'/>"
      "</Text></Shape></Scene></X3D>");
  auto fs = doc.scene.defs.at("F");
  const std::vector<JustifyChoices> want{JustifyChoices::MIDDLE, JustifyChoices::BEGIN};
  CHECK(dynamic_cast<FontStyle &>(*fs).getJustify() == want);
  const FieldInfo *justify = nullptr;
  for (const auto &f : fs->fields())
    if (f.x3dName == "justify") justify = &f;
  REQUIRE(justify);
  const std::string tokens = justify->getEnumString(*fs);
  CHECK(tokens == "MIDDLE BEGIN");
  justify->setEnumString(*fs, "END");
  justify->setEnumString(*fs, tokens);
  CHECK(dynamic_cast<FontStyle &>(*fs).getJustify() == want);
}
