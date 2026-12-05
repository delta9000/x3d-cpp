#include "doctest/doctest.h"
// Range-warning collection: validateRanges() per node + collectRangeWarnings()
// walk over the node graph. Surfaces out-of-range values the lenient read path
// keeps (the owed "+ warnings" half of the lenient-read policy).
#include "X3DRangeValidate.hpp"

#include "x3d/nodes/Appearance.hpp"
#include "x3d/nodes/Group.hpp"
#include "x3d/nodes/Material.hpp"
#include "x3d/nodes/OrthoViewpoint.hpp"
#include "x3d/nodes/TextureProjectorParallel.hpp"
#include "x3d/nodes/GeoCoordinate.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include "x3d/nodes/Shape.hpp"
#include "X3DParse.hpp"

#include <any>
#include <memory>
#include <string>
#include <vector>

using namespace x3d::core;
using namespace x3d::nodes;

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
  CHECK(range_detail::orthoFieldOfView4(*ortho).has_value());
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
        own[0].detail.find("above maximum of 1") != std::string::npos));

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

TEST_CASE("range warnings: SpotLight beamWidth compares against float32 bounds") {
  // beamWidth 1.570796 is the UOM's truncated pi/2 maximum. Widening that
  // float32 value to double gives 1.57079601...; compare using float32 bounds.
  const std::string boundary =
      "<X3D profile='Immersive' version='4.0'><Scene>"
      "<SpotLight beamWidth='1.570796'/>"
      "</Scene></X3D>";
  CHECK((x3d::codec::parseDocument(boundary).rangeWarnings.empty()));

  //      ...while one step of float precision above the maximum still warns.
  const std::string above =
      "<X3D profile='Immersive' version='4.0'><Scene>"
      "<SpotLight beamWidth='1.5708'/>"
      "</Scene></X3D>";
  CHECK((!x3d::codec::parseDocument(above).rangeWarnings.empty()));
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
