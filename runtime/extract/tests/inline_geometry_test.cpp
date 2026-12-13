// inline_geometry_test.cpp — X3D 4.1 InlineGeometry: the geometry node of the
// document its url names (the fragment's node, else the first geometry) stands
// in the Shape's geometry slot, takes solid and smooth, round-trips as the
// InlineGeometry, and follows url and load changes at run time.
#include "x3d/session.hpp"
#include "AssetDocumentResolvers.hpp"
#include "GeometryFields.hpp"
#include "XmlWriter.hpp"
#include "doctest/doctest.h"

#include <map>
#include <string>

namespace sdk = x3d::sdk;
using namespace x3d::runtime;
using namespace x3d::runtime::extract;

namespace {

std::string document(const std::string &body) {
  return "<X3D profile='Full' version='4.1'><Scene>" + body + "</Scene></X3D>";
}

const std::map<std::string, std::string> &files() {
  static const std::map<std::string, std::string> f = {
      {"/scene/meshes/box.x3d", document(R"(
        <Viewpoint DEF='Ignored' position='0 0 50'/>
        <Transform translation='5 0 0'><Shape><Appearance/>
          <IndexedFaceSet DEF='Faces' solid='true' creaseAngle='0.5' coordIndex='0 1 2 -1'>
            <Coordinate point='0 0 0 1 0 0 0 1 0'/>
          </IndexedFaceSet></Shape></Transform>
        <Shape><Sphere DEF='Ball' radius='3'/></Shape>)")},
      {"/scene/meshes/empty.x3d", document("<Group/>")},
  };
  return f;
}

x3d::codec::AssetDocumentResolvers loaders() {
  return x3d::codec::assetResolversFrom([](const std::string &url, AssetKind) {
    auto it = files().find(url);
    if (it == files().end()) return AssetResult::makeFailed();
    return AssetResult::makeReady({it->second.begin(), it->second.end()});
  });
}

std::unique_ptr<sdk::RuntimeSession> session(const std::string &body) {
  auto l = loaders();
  auto doc = sdk::parseDocument(document(body), sdk::Encoding::XML, "/scene", l.proto,
                                l.inlineScene);
  sdk::SessionOptions options;
  options.inlineResolver = l.inlineScene;
  options.baseUrl = "/scene";
  return sdk::RuntimeSession::create(std::move(doc), options);
}

const X3DNode *geometryOf(sdk::RuntimeSession &s, const char *shapeDef) {
  return geombounds::getNode(*s.scene().resolve(shapeDef), "geometry").get();
}

} // namespace

TEST_CASE("InlineGeometry: the first geometry of the document takes the slot") {
  auto s = session(R"(<Shape DEF='S'><InlineGeometry DEF='IG' url='"missing.x3d" "meshes/box.x3d"'/></Shape>)");
  CHECK(s->document().inlineWarnings.empty());
  const X3DNode *g = geometryOf(*s, "S");
  REQUIRE(g);
  CHECK(g->nodeTypeName() == "IndexedFaceSet");
  // solid FALSE and smooth TRUE (the defaults) replace the file's values.
  CHECK_FALSE(geombounds::getField<bool>(*g, "solid", true));
  CHECK(geombounds::getField<float>(*g, "creaseAngle", 0) == doctest::Approx(3.14159f));
  // Only the geometry is placed: not the file's Transform, Viewpoint or Sphere.
  const auto snap = s->fullSnapshot();
  REQUIRE(snap.added.size() == 1);
  CHECK(s->extractor().item(snap.added[0]).geometry.node == g);
  CHECK(s->extractor().item(snap.added[0]).worldTransform.m[12] == doctest::Approx(0.0f));
  CHECK(s->context().boundViewpoint() == nullptr);
  // Writers emit the InlineGeometry, not the loaded geometry.
  const std::string xml = x3d::codec::XmlWriter{}.writeDocument(s->document());
  CHECK(xml.find("<InlineGeometry DEF=\"IG\"") != std::string::npos);
  CHECK(xml.find("IndexedFaceSet") == std::string::npos);
}

TEST_CASE("InlineGeometry: a fragment names the geometry; solid and smooth apply") {
  auto s = session(R"(
<Shape DEF='A'><InlineGeometry url='"meshes/box.x3d#Ball"'/></Shape>
<Shape DEF='B'><InlineGeometry solid='true' smooth='false' url='"meshes/box.x3d#Faces"'/></Shape>
<Shape DEF='C'><InlineGeometry DEF='Bad' url='"meshes/box.x3d#Nope" "meshes/empty.x3d"'/></Shape>)");
  CHECK(geometryOf(*s, "A")->nodeTypeName() == "Sphere");
  const X3DNode *faces = geometryOf(*s, "B");
  CHECK(geombounds::getField<bool>(*faces, "solid", false));
  CHECK(geombounds::getField<float>(*faces, "creaseAngle", 1) == doctest::Approx(0.0f));
  CHECK_FALSE(geombounds::getField<bool>(*faces, "normalPerVertex", true));
  // Neither candidate has the geometry: the node stays, with typed reports.
  CHECK(geometryOf(*s, "C")->nodeTypeName() == "InlineGeometry");
  int malformed = 0, unresolved = 0;
  for (const auto &w : s->document().inlineWarnings) {
    if (w.inlineDEF != "Bad") continue;
    CHECK(w.resource.nodeType == "InlineGeometry");
    if (w.resource.reason == ResourceDiagnostic::Reason::Malformed) ++malformed;
    if (w.resource.reason == ResourceDiagnostic::Reason::Unresolved) ++unresolved;
  }
  CHECK(malformed == 2);
  CHECK(unresolved == 1);
}

TEST_CASE("InlineGeometry: load and url changes at run time") {
  auto s = session(R"(<Shape DEF='S'><InlineGeometry DEF='IG' load='false' url='"meshes/box.x3d#Ball"'/></Shape>)");
  CHECK(s->fullSnapshot().added.empty());
  auto ig = s->scene().resolve("IG");
  REQUIRE(s->context().writeField(ig.get(), "load", true) == FieldWriteResult::Ok);
  s->tick(0);
  CHECK(geometryOf(*s, "S")->nodeTypeName() == "Sphere");
  CHECK(s->delta().added.size() == 1);

  REQUIRE(s->context().writeField(ig.get(), "url",
                                  MFString{"meshes/box.x3d#Faces"}) == FieldWriteResult::Ok);
  s->tick(0.1);
  CHECK(geometryOf(*s, "S")->nodeTypeName() == "IndexedFaceSet");

  REQUIRE(s->context().writeField(ig.get(), "load", false) == FieldWriteResult::Ok);
  s->tick(0.2);
  CHECK(geometryOf(*s, "S") == ig.get());
  CHECK(s->fullSnapshot().added.empty());
}
